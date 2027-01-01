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


def query_of(request, name):
    """The first value of a name in the query, or None."""
    return next((value for key, value in parse_qsl(request.query, keep_blank_values=True) if key == name), None)


def authorized(headers, token):
    """Whether a request may be answered. Every request may when the token is empty."""
    if not token:
        return True
    # Header values arrive decoded as Latin-1, so this gives the bytes that were sent.
    sent = headers.get("Authorization", "").rstrip(" \t").encode("latin-1", "replace")
    return hmac.compare_digest(sent, b"Bearer " + token.encode(errors="surrogateescape"))


def takes_any_method(path, headers, token):
    """Whether route() answers also the methods that the server does not know."""
    return not authorized(headers, token) or split(path) in (["stats"], ["tasks", "complete"])


def split(path):
    return [unquote(part) for part in path.split("/")[1:]]


def number_in_query(request, name, default, lowest, highest=None):
    """A number from the query. Raises ValueError when it is not one or out of range."""
    text = query_of(request, name)
    if text is None:
        return default
    if re.fullmatch(r"-?[0-9]+", text):
        # int() refuses thousands of digits, and any number this long is past every limit here.
        digits = text.lstrip("-").lstrip("0")
        number = int(text) if len(digits) <= 18 else (-1 if text[0] == "-" else store.LARGEST_INTEGER)
        if number >= lowest and (highest is None or number <= highest):
            return number
    upper = "" if highest is None else f" to {highest}"
    raise ValueError(f"{name} must be an integer from {lowest}{upper}")


def list_tasks(request, database):
    """GET /tasks, with done, q, tag, limit and offset to select."""
    done = query_of(request, "done")
    if done not in (None, "true", "false"):
        return problem(400, "done must be true or false")
    try:
        limit = number_in_query(request, "limit", 50, 1, 100)
        offset = number_in_query(request, "offset", 0, 0)
    except ValueError as error:
        return problem(400, str(error))
    tasks, total = store.matching(
        database,
        done=None if done is None else done == "true",
        text=query_of(request, "q") or "",
        tag=query_of(request, "tag"),
        limit=limit,
        offset=offset,
    )
    return Response(200, [store.show_task(task) for task in tasks], {"X-Total-Count": str(total)})


def etag(task):
    return f'"{task.version}"'


def one(status, task, headers=None):
    return Response(status, store.show_task(task), {"ETag": etag(task), **(headers or {})})


CHECKS = {"title": store.check_title, "priority": store.check_priority, "tags": store.check_tags}


def checked_fields(body):
    """The title, priority and tags that are in a body, checked. Raises ValueError."""
    return {name: check(body[name]) for name, check in CHECKS.items() if name in body}


def create_task(request, database):
    """POST /tasks with {"title": "..."}, and priority and tags when wanted."""
    try:
        body = json.loads(request.body)
    except ValueError as error:
        return problem(400, str(error))
    if not isinstance(body, dict):
        body = {}
    try:
        fields = checked_fields({"title": None, **body})
    except ValueError as error:
        return problem(422, str(error))
    with store.transaction(database):
        id = store.add(database, fields["title"], fields.get("priority", 2), fields.get("tags", ()))
        task = store.find(database, id)
    return one(201, task, {"Location": f"/tasks/{id}"})


def change_task(request, database, task):
    """PUT /tasks/ID with any of title, done, priority and tags. What is missing stays as it is."""
    try:
        body = json.loads(request.body)
    except ValueError as error:
        return problem(400, str(error))
    if not isinstance(body, dict):
        body = {}
    try:
        changed = replace(task, **checked_fields(body))
    except ValueError as error:
        return problem(422, str(error))
    if "done" in body:
        if not isinstance(body["done"], bool):
            return problem(422, "done must be true or false")
        changed = replace(changed, done=body["done"])
    if changed != task:
        changed = replace(changed, version=task.version + 1)
        store.update(database, changed)
    return one(200, changed)


def complete_tasks(request, database):
    """POST /tasks/complete with {"ids": [...]}."""
    try:
        body = json.loads(request.body)
    except ValueError as error:
        return problem(400, str(error))
    ids = body.get("ids") if isinstance(body, dict) else None
    if not isinstance(ids, list) or not 1 <= len(ids) <= 100 or not all(type(id) is int for id in ids):
        return problem(422, "ids must be a list of 1 to 100 integers")
    with store.transaction(database):
        if any(store.find(database, id) is None for id in ids):
            return problem(404, "no such task")
        changed = store.complete(database, ids)
    return Response(200, {"changed": changed})


def one_task(request, database, id):
    writes = request.method in ("PUT", "DELETE")
    # The task must not change between reading it, comparing If-Match and writing.
    with store.transaction(database, writes):
        task = store.find(database, int(id)) if re.fullmatch(r"-?[0-9]{1,18}", id) else None
        if task is None:
            return problem(404, "no such task")
        if request.method in ("GET", "HEAD"):
            return one(200, task)
        if not writes:
            return not_allowed("GET, PUT, DELETE")
        wanted = request.headers.get("If-Match")
        if wanted is not None and wanted.strip() != etag(task):
            return problem(412, "the task has another version")
        if request.method == "PUT":
            return change_task(request, database, task)
        store.remove(database, task.id)
        return Response(204)


def route(request, database, token=""):
    """The answer to a request. Open the database ":memory:" to test it without a server or a file."""
    if not authorized(request.headers, token):
        return Response(401, {"error": "a valid token is needed"}, {"WWW-Authenticate": "Bearer"})
    path = split(request.path)
    if path == ["stats"]:
        if request.method in ("GET", "HEAD"):
            return Response(200, store.statistics(database))
        return not_allowed("GET")
    if path[:1] != ["tasks"] or len(path) > 2:
        return problem(404, "not found")
    if path == ["tasks", "complete"]:
        if request.method == "POST":
            return complete_tasks(request, database)
        return not_allowed("POST")
    if len(path) == 2:
        return one_task(request, database, path[1])
    if request.method in ("GET", "HEAD"):
        return list_tasks(request, database)
    if request.method == "POST":
        return create_task(request, database)
    return not_allowed("GET, POST")
