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


def shown(tasks):
    return Response(200, [store.show_task(task) for task in tasks])


def list_tasks(request, database):
    """GET /tasks, with ?done=true or ?done=false to select."""
    wanted = query_of(request, "done")
    if wanted is None:
        return shown(store.all_tasks(database))
    if wanted in ("true", "false"):
        return shown(store.with_state(database, wanted == "true"))
    return problem(400, "done must be true or false")


def create_task(request, database):
    """POST /tasks with {"title": "..."}."""
    try:
        body = json.loads(request.body)
    except ValueError as error:
        return problem(400, str(error))
    try:
        title = store.check_title(body.get("title") if isinstance(body, dict) else None)
    except ValueError as error:
        return problem(422, str(error))
    id = store.add(database, title)
    return Response(201, store.show_task(store.Task(id, title, False)), {"Location": f"/tasks/{id}"})


def change_task(request, database, task):
    """PUT /tasks/ID with a title, done or both. What is missing stays as it is."""
    try:
        body = json.loads(request.body)
    except ValueError as error:
        return problem(400, str(error))
    changed = task
    if isinstance(body, dict) and "title" in body:
        try:
            changed = replace(changed, title=store.check_title(body["title"]))
        except ValueError as error:
            return problem(422, str(error))
    if isinstance(body, dict) and "done" in body:
        if not isinstance(body["done"], bool):
            return problem(422, "done must be true or false")
        changed = replace(changed, done=body["done"])
    store.update(database, changed)
    return Response(200, store.show_task(changed))


def one_task(request, database, id):
    task = store.find(database, int(id)) if re.fullmatch(r"-?[0-9]{1,18}", id) else None
    if task is None:
        return problem(404, "no such task")
    if request.method in ("GET", "HEAD"):
        return Response(200, store.show_task(task))
    if request.method == "PUT":
        return change_task(request, database, task)
    if request.method == "DELETE":
        store.remove(database, task.id)
        return Response(204)
    return not_allowed("GET, PUT, DELETE")


def route(request, database):
    """The answer to a request. Open the database ":memory:" to test it without a server or a file."""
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
