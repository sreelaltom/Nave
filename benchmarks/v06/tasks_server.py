"""The tasks API of examples/backend with Python's standard library: tasks_server.py PORT FILE."""
import http.server
import json
import os
import sys
import threading
import urllib.parse

lock = threading.Lock()
path = sys.argv[2]
state = {"next": 1, "tasks": []}
if os.path.exists(path):
    with open(path, encoding="utf-8") as file:
        state = json.load(file)


def store():
    with open(path + ".part", "w", encoding="utf-8") as file:
        json.dump(state, file)
        file.flush()
        os.fsync(file.fileno())
    os.replace(path + ".part", path)


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    disable_nagle_algorithm = True
    wbufsize = -1

    def log_message(self, *_):
        pass

    def reply(self, status, value=None):
        body = b"" if value is None else json.dumps(value).encode()
        self.send_response(status)
        if value is not None:
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def handle_request(self):
        body = self.rfile.read(int(self.headers.get("Content-Length", 0)))
        target = urllib.parse.urlsplit(self.path)
        parts = target.path.split("/")[1:]
        if parts[0] != "tasks" or len(parts) > 2:
            return self.reply(404, {"error": "not found"})
        with lock:
            if len(parts) == 1:
                return self.listing(target.query) if self.command == "GET" else self.create(body)
            task = next((task for task in state["tasks"] if str(task["id"]) == parts[1]), None)
            if task is None:
                return self.reply(404, {"error": "no such task"})
            if self.command == "DELETE":
                state["tasks"].remove(task)
                store()
                return self.reply(204)
            if self.command == "PUT":
                task.update({k: v for k, v in json.loads(body).items() if k in ("title", "done")})
                store()
            self.reply(200, task)

    def listing(self, query):
        wanted = urllib.parse.parse_qs(query).get("done")
        self.reply(200, [task for task in state["tasks"] if not wanted or json.dumps(task["done"]) == wanted[0]])

    def create(self, body):
        try:
            title = json.loads(body)["title"].strip()
        except (ValueError, KeyError, TypeError, AttributeError):
            return self.reply(422, {"error": "title must be a text"})
        if not 1 <= len(title) <= 200:
            return self.reply(422, {"error": "title must have 1 to 200 characters"})
        task = {"id": state["next"], "title": title, "done": False}
        state["next"] += 1
        state["tasks"].append(task)
        store()
        self.reply(201, task)

    do_GET = do_POST = do_PUT = do_DELETE = handle_request


class Server(http.server.ThreadingHTTPServer):
    request_queue_size = 1024

    def handle_error(self, *_):
        pass  # The load generator resets its connections at the end.


server = Server(("127.0.0.1", int(sys.argv[1])), Handler)
print(f"Listening on http://127.0.0.1:{server.server_port}", flush=True)
server.serve_forever()
