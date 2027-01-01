import json
import re
from dataclasses import dataclass, field, replace
from urllib.parse import parse_qsl, unquote

import tasks as store

DIGITS = re.compile(r"[0-9]{1,18}")
ID = re.compile(r"-?[0-9]{1,18}")
MAX_OFFSET = 10**18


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


def query_of(request, name):
    """The first value of a name in the query, or None."""
    return next((value for key, value in parse_qsl(request.query, keep_blank_values=True) if key == name), None)


def etag(task):
    return {"ETag": f'"{task.version}"'}


def page_number(request, name, default, low, high):
    """An integer of the query from low to high, the default when it is missing, or None when it is not valid."""
    text = query_of(request, name)
    if text is None:
        return default
    if not DIGITS.fullmatch(text) or not low <= int(text) <= high:
        return None
    return int(text)


def list_tasks(request, database):
    """GET /tasks with the filters done, q and tag, and the paging limit and offset."""
    wanted = query_of(request, "done")
    done = None
    if wanted is not None:
        if wanted not in ("true", "false"):
            return problem(400, "done must be true or false")
        done = wanted == "true"
    limit = page_number(request, "limit", 50, 1, 100)
    offset = page_number(request, "offset", 0, 0, MAX_OFFSET)
    if limit is None or offset is None:
        return problem(400, "limit must be 1 to 100 and offset at least 0")
    tasks, total = store.search(
        database, done=done, text=query_of(request, "q"), tag=query_of(request, "tag"), limit=limit, offset=offset
    )
    return Response(200, [store.show_task(task) for task in tasks], {"X-Total-Count": str(total)})


def create_task(request, database):
    """POST /tasks with {"title": "...", "priority": 1, "tags": [...]}. Priority and tags are optional."""
    try:
        body = json.loads(request.body)
    except ValueError as error:
        return problem(400, str(error))
    fields = body if isinstance(body, dict) else {}
    try:
        title = store.check_title(fields.get("title"))
        priority = store.check_priority(fields["priority"]) if "priority" in fields else 2
        tags = store.check_tags(fields["tags"]) if "tags" in fields else ()
    except ValueError as error:
        return problem(422, str(error))
    id = store.add(database, title, priority, tags)
    task = store.find(database, id)
    return Response(201, store.show_task(task), {"Location": f"/tasks/{id}", **etag(task)})


def change_task(request, database, task):
    """PUT /tasks/ID with any of title, done, priority and tags. What is missing stays as it is."""
    try:
        body = json.loads(request.body)
    except ValueError as error:
        return problem(400, str(error))
    fields = body if isinstance(body, dict) else {}
    changed = task
    try:
        if "title" in fields:
            changed = replace(changed, title=store.check_title(fields["title"]))
        if "done" in fields:
            if not isinstance(fields["done"], bool):
                raise ValueError("done must be true or false")
            changed = replace(changed, done=fields["done"])
        if "priority" in fields:
            changed = replace(changed, priority=store.check_priority(fields["priority"]))
        if "tags" in fields:
            changed = replace(changed, tags=store.check_tags(fields["tags"]))
    except ValueError as error:
        return problem(422, str(error))
    if changed != task:
        changed = replace(changed, version=task.version + 1)
        store.update(database, changed)
    return Response(200, store.show_task(changed), etag(changed))


def check_match(request, task):
    """412 when the If-Match header is there and does not name the current version, else None."""
    wanted = request.headers.get("If-Match")
    if wanted is not None and wanted.strip() != f'"{task.version}"':
        return problem(412, "the task has changed; read it again")
    return None


def one_task(request, database, id):
    task = store.find(database, int(id)) if ID.fullmatch(id) else None
    if task is None:
        return problem(404, "no such task")
    if request.method in ("GET", "HEAD"):
        return Response(200, store.show_task(task), etag(task))
    if request.method in ("PUT", "DELETE"):
        refused = check_match(request, task)
        if refused:
            return refused
        if request.method == "PUT":
            return change_task(request, database, task)
        store.remove(database, task.id)
        return Response(204)
    return not_allowed("GET, PUT, DELETE")


def complete_tasks(request, database):
    """POST /tasks/complete with {"ids": [1, 2]}. Gives how many tasks were not done before."""
    if request.method != "POST":
        return not_allowed("POST")
    try:
        body = json.loads(request.body)
    except ValueError as error:
        return problem(400, str(error))
    ids = body.get("ids") if isinstance(body, dict) else None
    if not (isinstance(ids, list) and 1 <= len(ids) <= 100 and all(type(id) is int for id in ids)):
        return problem(422, "ids must be a list of 1 to 100 integers")
    changed = store.complete(database, ids)
    if changed is None:
        return problem(404, "no such task")
    return Response(200, {"changed": changed})


def route(request, database):
    """The answer to a request. Open the database ":memory:" to test it without a server or a file."""
    path = [unquote(part) for part in request.path.split("/")[1:]]
    if path == ["stats"]:
        if request.method not in ("GET", "HEAD"):
            return not_allowed("GET")
        return Response(200, store.stats(database))
    if not path or path[0] != "tasks" or len(path) > 2:
        return problem(404, "not found")
    if path == ["tasks", "complete"]:
        return complete_tasks(request, database)
    if len(path) == 2:
        return one_task(request, database, path[1])
    if request.method in ("GET", "HEAD"):
        return list_tasks(request, database)
    if request.method == "POST":
        return create_task(request, database)
    return not_allowed("GET, POST")
