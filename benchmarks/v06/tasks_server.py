"""The tasks API of examples/backend with Python's standard library: tasks_server.py PORT FILE."""
import http.server
import json
import sqlite3
import sys
import threading
import urllib.parse

lock = threading.Lock()
database = sqlite3.connect(sys.argv[2], isolation_level=None, check_same_thread=False)
database.execute("PRAGMA journal_mode = WAL")
database.execute("CREATE TABLE IF NOT EXISTS tasks (id INTEGER PRIMARY KEY AUTOINCREMENT, title TEXT NOT NULL, done INTEGER NOT NULL DEFAULT 0)")


def tasks(condition="", *values):
    rows = database.execute(f"SELECT id, title, done FROM tasks {condition} ORDER BY id", values)
    return [{"id": row[0], "title": row[1], "done": bool(row[2])} for row in rows]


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
            task = tasks("WHERE id = ?", parts[1])
            if not task:
                return self.reply(404, {"error": "no such task"})
            task = task[0]
            if self.command == "DELETE":
                database.execute("DELETE FROM tasks WHERE id = ?", (task["id"],))
                return self.reply(204)
            if self.command == "PUT":
                task.update({k: v for k, v in json.loads(body).items() if k in ("title", "done")})
                database.execute("UPDATE tasks SET title = ?, done = ? WHERE id = ?", (task["title"], task["done"], task["id"]))
            self.reply(200, task)

    def listing(self, query):
        wanted = urllib.parse.parse_qs(query).get("done")
        self.reply(200, tasks("WHERE done = ?", wanted[0] == "true") if wanted else tasks())

    def create(self, body):
        try:
            title = json.loads(body)["title"].strip()
        except (ValueError, KeyError, TypeError, AttributeError):
            return self.reply(422, {"error": "title must be a text"})
        if not 1 <= len(title) <= 200:
            return self.reply(422, {"error": "title must have 1 to 200 characters"})
        added = database.execute("INSERT INTO tasks (title) VALUES (?)", (title,))
        self.reply(201, {"id": added.lastrowid, "title": title, "done": False})

    do_GET = do_POST = do_PUT = do_DELETE = handle_request


class Server(http.server.ThreadingHTTPServer):
    request_queue_size = 1024

    def handle_error(self, *_):
        pass  # The load generator resets its connections at the end.


server = Server(("127.0.0.1", int(sys.argv[1])), Handler)
print(f"Listening on http://127.0.0.1:{server.server_port}", flush=True)
server.serve_forever()
