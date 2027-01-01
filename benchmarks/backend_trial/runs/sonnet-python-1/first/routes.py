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


def authorized(request, token):
    """Whether the request may be answered. An empty token lets every request in."""
    if not token:
        return True
    # The server reads headers as Latin-1, so this gives the bytes that the client sent.
    given = (request.headers.get("Authorization") or "").encode("latin-1", "replace")
    return hmac.compare_digest(given, ("Bearer " + token).encode("utf-8", "surrogateescape"))


def unauthorized():
    return Response(401, {"error": "a valid token is needed"}, {"WWW-Authenticate": "Bearer"})


def query_of(request, name):
    """The first value of a name in the query, or None."""
    return next((value for key, value in parse_qsl(request.query, keep_blank_values=True) if key == name), None)


def number_of(text, default):
    """The integer in a query value, or None when it is not one."""
    if text is None:
        return default
    match = re.fullmatch(r"(-?)0*([0-9]+)", text)
    if match is None:
        return None
    sign, digits = match.groups()
    # Very long numbers are cut to one that is still larger than any count of tasks.
    number = int(digits) if len(digits) <= 19 else store.LARGEST
    return -number if sign else number


def etag(task):
    return f'"{task.version}"'


def shown(status, task, headers=None):
    return Response(status, store.show_task(task), {**(headers or {}), "ETag": etag(task)})


def list_tasks(request, database):
    """GET /tasks, with done, q, tag, limit and offset in the query."""
    done = query_of(request, "done")
    if done not in (None, "true", "false"):
        return problem(400, "done must be true or false")
    limit = number_of(query_of(request, "limit"), 50)
    if limit is None or not 1 <= limit <= 100:
        return problem(400, "limit must be an integer from 1 to 100")
    offset = number_of(query_of(request, "offset"), 0)
    if offset is None or offset < 0:
        return problem(400, "offset must be an integer of at least 0")
    with store.transaction(database):
        tasks, total = store.select(
            database,
            done=None if done is None else done == "true",
            text=query_of(request, "q") or "",
            tag=query_of(request, "tag"),
            limit=limit,
            offset=offset,
        )
    return Response(200, [store.show_task(task) for task in tasks], {"X-Total-Count": str(total)})


def body_of(request):
    """The JSON of the body. Raises ValueError when it is not JSON."""
    return json.loads(request.body)


# The fields that a client can set, with their checks.
CHECKS = {
    "title": store.check_title,
    "done": store.check_done,
    "priority": store.check_priority,
    "tags": store.check_tags,
}


def create_task(request, database):
    """POST /tasks with {"title": "..."}, and priority and tags when wanted."""
    try:
        body = body_of(request)
    except ValueError as error:
        return problem(400, str(error))
    if not isinstance(body, dict):
        body = {}
    try:
        title = CHECKS["title"](body.get("title"))
        priority = CHECKS["priority"](body.get("priority", 2))
        tags = CHECKS["tags"](body.get("tags", []))
    except ValueError as error:
        return problem(422, str(error))
    with store.transaction(database, "IMMEDIATE"):
        task = store.add(database, title, priority, tags)
    return shown(201, task, {"Location": f"/tasks/{task.id}"})


def change_task(request, database, task):
    """PUT /tasks/ID with any of title, done, priority and tags. What is missing stays as it is."""
    try:
        body = body_of(request)
    except ValueError as error:
        return problem(400, str(error))
    changes = {}
    if isinstance(body, dict):
        try:
            changes = {name: check(body[name]) for name, check in CHECKS.items() if name in body}
        except ValueError as error:
            return problem(422, str(error))
    changed = replace(task, **changes)
    if changed != task:
        changed = replace(changed, version=task.version + 1)
        store.update(database, changed)
    return shown(200, changed)


def one_task(request, database, id):
    number = int(id) if re.fullmatch(r"-?[0-9]{1,18}", id) else None
    if request.method not in ("GET", "HEAD", "PUT", "DELETE"):
        if number is None or store.find(database, number) is None:
            return problem(404, "no such task")
        return not_allowed("GET, PUT, DELETE")
    mode = "DEFERRED" if request.method in ("GET", "HEAD") else "IMMEDIATE"
    # One transaction, so that nobody changes the task between the check of If-Match and the change.
    with store.transaction(database, mode):
        task = None if number is None else store.find(database, number)
        if task is None:
            return problem(404, "no such task")
        if request.method in ("GET", "HEAD"):
            return shown(200, task)
        expected = request.headers.get("If-Match")
        if expected is not None and expected != etag(task):
            return problem(412, "the task has another version")
        if request.method == "PUT":
            return change_task(request, database, task)
        store.remove(database, task.id)
        return Response(204)


def complete_tasks(request, database):
    """POST /tasks/complete with {"ids": [1, 2]}."""
    if request.method != "POST":
        return not_allowed("POST")
    try:
        body = body_of(request)
    except ValueError as error:
        return problem(400, str(error))
    ids = body.get("ids") if isinstance(body, dict) else None
    if not isinstance(ids, list) or not 1 <= len(ids) <= 100 or not all(type(id) is int for id in ids):
        return problem(422, "ids must be a list of 1 to 100 integers")
    with store.transaction(database, "IMMEDIATE"):
        if any(store.find(database, id) is None for id in ids):
            return problem(404, "no such task")
        changed = store.complete(database, ids)
    return Response(200, {"changed": changed})


def statistics(request, database):
    """GET /stats."""
    if request.method not in ("GET", "HEAD"):
        return not_allowed("GET")
    with store.transaction(database):
        return Response(200, store.statistics(database))


def parts_of(path):
    return [unquote(part) for part in path.split("/")[1:]]


def takes_any_method(path):
    """Whether every other method gets 405 here, also one that the server does not know."""
    return parts_of(path) in (["tasks", "complete"], ["stats"])


def route(request, database):
    """The answer to a request. Open the database ":memory:" to test it without a server or a file."""
    path = parts_of(request.path)
    if path == ["stats"]:
        return statistics(request, database)
    if path == ["tasks", "complete"]:
        return complete_tasks(request, database)
    if not path or path[0] != "tasks" or len(path) > 2:
        return problem(404, "not found")
    if len(path) == 2:
        return one_task(request, database, path[1])
    if request.method in ("GET", "HEAD"):
        return list_tasks(request, database)
    if request.method == "POST":
        return create_task(request, database)
    return not_allowed("GET, POST")
