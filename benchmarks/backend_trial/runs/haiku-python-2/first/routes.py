import hmac
import json
import re
from dataclasses import dataclass, field, replace
from urllib.parse import parse_qsl, unquote

import tasks as store


@dataclass
class Request:
    method: str
    path: str
    query: str
    headers: object  # Has get(name), which ignores case.
    body: bytes


@dataclass
class Response:
    status: int
    value: object = None  # Sent as JSON, or no body for None.
    headers: dict = field(default_factory=dict)


def problem(status, message):
    return Response(status, {"error": message})


def not_allowed(methods):
    return Response(405, {"error": "use " + methods}, {"Allow": methods})


def unauthorized():
    return Response(401, {"error": "a valid token is needed"}, {"WWW-Authenticate": "Bearer"})


def authorized(request, token):
    given = request.headers.get("Authorization") or ""
    return hmac.compare_digest(given.encode(), f"Bearer {token}".encode())


def etag(task):
    return f'"{task.version}"'


def query_of(request, name):
    """The first value of a name in the query, or None."""
    return next((value for key, value in parse_qsl(request.query, keep_blank_values=True) if key == name), None)


def whole_number(text, default, low, high):
    """The number in a query value, the default when it is missing, or None when it is not a whole number in the range."""
    if text is None:
        return default
    if not re.fullmatch(r"[0-9]{1,18}", text):
        return None
    number = int(text)
    return number if low <= number <= high else None


def list_tasks(request, database):
    """GET /tasks, with the filters done, q and tag, and the pages limit and offset."""
    done = query_of(request, "done")
    if done not in (None, "true", "false"):
        return problem(400, "done must be true or false")
    limit = whole_number(query_of(request, "limit"), 50, 1, 100)
    if limit is None:
        return problem(400, "limit must be a whole number from 1 to 100")
    offset = whole_number(query_of(request, "offset"), 0, 0, 10**18 - 1)
    if offset is None:
        return problem(400, "offset must be a whole number of at least 0")
    tasks, total = store.list_tasks(
        database,
        done=None if done is None else done == "true",
        search=query_of(request, "q") or None,
        tag=query_of(request, "tag"),
        limit=limit,
        offset=offset,
    )
    return Response(200, [store.show_task(task) for task in tasks], {"X-Total-Count": str(total)})


def create_task(request, database):
    """POST /tasks with {"title": "...", "priority": 2, "tags": [...]}. Only the title is needed."""
    try:
        body = json.loads(request.body)
    except ValueError as error:
        return problem(400, str(error))
    source = body if isinstance(body, dict) else {}
    try:
        task = store.Task(
            0,
            store.check_title(source.get("title")),
            False,
            store.check_priority(source.get("priority", 2)),
            1,
            store.check_tags(source.get("tags", [])),
        )
    except ValueError as error:
        return problem(422, str(error))
    stored = replace(task, id=store.add(database, task))
    return Response(201, store.show_task(stored), {"Location": f"/tasks/{stored.id}", "ETag": etag(stored)})


def change_task(request, database, task):
    """PUT /tasks/ID with any of title, done, priority and tags. What is missing stays as it is."""
    try:
        body = json.loads(request.body)
    except ValueError as error:
        return problem(400, str(error))
    source = body if isinstance(body, dict) else {}
    try:
        title = store.check_title(source["title"]) if "title" in source else task.title
        priority = store.check_priority(source["priority"]) if "priority" in source else task.priority
        tags = store.check_tags(source["tags"]) if "tags" in source else task.tags
    except ValueError as error:
        return problem(422, str(error))
    if "done" in source and not isinstance(source["done"], bool):
        return problem(422, "done must be true or false")
    changed = replace(task, title=title, done=source.get("done", task.done), priority=priority, tags=tags)
    if changed != task:
        changed = replace(changed, version=task.version + 1)
        store.save(database, changed)
    return Response(200, store.show_task(changed), {"ETag": etag(changed)})


def one_task(request, database, id):
    task = store.find(database, int(id)) if re.fullmatch(r"-?[0-9]{1,18}", id) else None
    if task is None:
        return problem(404, "no such task")
    if request.method in ("GET", "HEAD"):
        return Response(200, store.show_task(task), {"ETag": etag(task)})
    if request.method not in ("PUT", "DELETE"):
        return not_allowed("GET, PUT, DELETE")
    condition = request.headers.get("If-Match")
    if condition is not None and condition.strip() != etag(task):
        return problem(412, "the task was changed, so read it again")
    if request.method == "PUT":
        return change_task(request, database, task)
    store.remove(database, task.id)
    return Response(204)


def complete_tasks(request, database):
    """POST /tasks/complete with {"ids": [...]}. Marks all the tasks done, or changes none."""
    if request.method != "POST":
        return not_allowed("POST")
    try:
        body = json.loads(request.body)
    except ValueError as error:
        return problem(400, str(error))
    ids = body.get("ids") if isinstance(body, dict) else None
    if not isinstance(ids, list) or not 1 <= len(ids) <= 100 or not all(store.is_integer(i) for i in ids):
        return problem(422, "ids must be a list of 1 to 100 integers")
    wanted = sorted(set(ids))
    tasks = [store.find(database, i) if -2**63 <= i < 2**63 else None for i in wanted]
    if any(task is None for task in tasks):
        return problem(404, "some of the tasks do not exist")
    changing = [replace(task, done=True, version=task.version + 1) for task in tasks if not task.done]
    store.complete(database, changing)
    return Response(200, {"changed": len(changing)})


def route(request, database, token=""):
    """The answer to a request. Open the database ":memory:" to test it without a server or a file."""
    if token and not authorized(request, token):
        return unauthorized()
    path = [unquote(part) for part in request.path.split("/")[1:]]
    if path == ["stats"]:
        if request.method not in ("GET", "HEAD"):
            return not_allowed("GET")
        return Response(200, store.statistics(database))
    if not path or path[0] != "tasks" or len(path) > 2:
        return problem(404, "not found")
    if len(path) == 2:
        if path[1] == "complete":
            return complete_tasks(request, database)
        return one_task(request, database, path[1])
    if request.method in ("GET", "HEAD"):
        return list_tasks(request, database)
    if request.method == "POST":
        return create_task(request, database)
    return not_allowed("GET, POST")
