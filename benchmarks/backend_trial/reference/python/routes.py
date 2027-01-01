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


def query_of(request, name):
    """The first value of a name in the query, or None."""
    return next((value for key, value in parse_qsl(request.query, keep_blank_values=True) if key == name), None)


def whole(text, default, low, high):
    """A number from a query, or None when it is invalid."""
    if text is None:
        return default
    return int(text) if re.fullmatch("[0-9]{1,18}", text) and low <= int(text) <= high else None


def list_tasks(request, database):
    """GET /tasks with the filters done, q and tag, and limit and offset."""
    wanted = query_of(request, "done")
    limit, offset = whole(query_of(request, "limit"), 50, 1, 100), whole(query_of(request, "offset"), 0, 0, 10 ** 18)
    if wanted not in (None, "true", "false"):
        return problem(400, "done must be true or false")
    if limit is None or offset is None:
        return problem(400, "limit must be 1 to 100 and offset at least 0")
    tasks, total = store.select(database, None if wanted is None else wanted == "true", query_of(request, "q") or "", query_of(request, "tag"), limit, offset)
    return Response(200, [store.show_task(task) for task in tasks], {"X-Total-Count": str(total)})


CHECKS = {"title": store.check_title, "priority": store.check_priority, "tags": store.check_tags}


def with_tag(status, task, **headers):
    return Response(status, store.show_task(task), {"ETag": f'"{task.version}"', **headers})


def create_task(request, database):
    """POST /tasks with a title, and optionally priority and tags."""
    try:
        body = json.loads(request.body)
    except ValueError as error:
        return problem(400, str(error))
    body = body if isinstance(body, dict) else {}
    try:
        task = store.Task(0, store.check_title(body.get("title")), **{name: CHECKS[name](body[name]) for name in ("priority", "tags") if name in body})
    except ValueError as error:
        return problem(422, str(error))
    id = store.add(database, task)
    return with_tag(201, replace(task, id=id), Location=f"/tasks/{id}")


def change_task(request, database, task):
    """PUT /tasks/ID. What is missing stays as it is."""
    try:
        body = json.loads(request.body)
    except ValueError as error:
        return problem(400, str(error))
    body = body if isinstance(body, dict) else {}
    try:
        changed = replace(task, **{name: check(body[name]) for name, check in CHECKS.items() if name in body})
    except ValueError as error:
        return problem(422, str(error))
    if "done" in body:
        if not isinstance(body["done"], bool):
            return problem(422, "done must be true or false")
        changed = replace(changed, done=body["done"])
    if changed != task:
        changed = replace(changed, version=task.version + 1)
        store.update(database, changed)
    return with_tag(200, changed)


def complete_tasks(request, database):
    """POST /tasks/complete with {"ids": [...]}."""
    if request.method != "POST":
        return not_allowed("POST")
    try:
        body = json.loads(request.body)
    except ValueError as error:
        return problem(400, str(error))
    ids = body.get("ids") if isinstance(body, dict) else None
    if not isinstance(ids, list) or not 1 <= len(ids) <= 100 or any(type(id) is not int for id in ids):
        return problem(422, "ids must be a list of 1 to 100 integers")
    changed = store.complete(database, ids)
    return problem(404, "no such task") if changed is None else Response(200, {"changed": changed})


def one_task(request, database, id):
    task = store.find(database, int(id)) if re.fullmatch(r"-?[0-9]{1,18}", id) else None
    if task is None:
        return problem(404, "no such task")
    if request.method in ("PUT", "DELETE") and request.headers.get("If-Match") not in (None, f'"{task.version}"'):
        return problem(412, "the task has another version")
    if request.method in ("GET", "HEAD"):
        return with_tag(200, task)
    if request.method == "PUT":
        return change_task(request, database, task)
    if request.method == "DELETE":
        store.remove(database, task.id)
        return Response(204)
    return not_allowed("GET, PUT, DELETE")


def route(request, database, token):
    """The answer to a request. Open the database ":memory:" to test it without a server or a file."""
    if token and request.headers.get("Authorization") != f"Bearer {token}":
        return Response(401, {"error": "a token is needed"}, {"WWW-Authenticate": "Bearer"})
    if request.path == "/stats":
        return Response(200, store.statistics(database)) if request.method in ("GET", "HEAD") else not_allowed("GET")
    if request.path == "/tasks/complete":
        return complete_tasks(request, database)
    path = [unquote(part) for part in request.path.split("/")[1:]]
    if path[0] != "tasks" or len(path) > 2:
        return problem(404, "not found")
    if len(path) == 2:
        return one_task(request, database, path[1])
    if request.method in ("GET", "HEAD"):
        return list_tasks(request, database)
    if request.method == "POST":
        return create_task(request, database)
    return not_allowed("GET, POST")
