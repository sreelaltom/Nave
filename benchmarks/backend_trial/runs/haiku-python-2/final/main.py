import http.server
import json
import sqlite3
import sys

import routes
import tasks as store


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    timeout = 1

    def log_message(self, *arguments):
        pass

    def answer(self):
        length = int(self.headers.get("Content-Length", 0))
        path, _, query = self.path.partition("?")
        request = routes.Request(self.command, path, query, self.headers, self.rfile.read(length))
        try:
            response = routes.route(request, self.server.database, self.server.token)
        except sqlite3.Error:
            # The reason stays on the server, as it can reveal paths and table names.
            response = routes.problem(500, "the database does not work")
        body = b"" if response.value is None else json.dumps(response.value, ensure_ascii=False).encode()
        self.send_response(response.status)
        for name, value in response.headers.items():
            self.send_header(name, value)
        if response.value is not None:
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    do_GET = do_HEAD = do_POST = do_PUT = do_PATCH = do_DELETE = answer


def main():
    port, path = int(sys.argv[1]), sys.argv[2]
    token = sys.argv[3] if len(sys.argv) > 3 else ""
    try:
        database = store.open_database(path)
    except sqlite3.Error as error:
        print(f"{path}: {error}")
        return
    server = http.server.HTTPServer(("127.0.0.1", port), Handler)
    server.database = database
    server.token = token
    print(f"Listening on http://127.0.0.1:{server.server_port}", flush=True)
    server.serve_forever()


if __name__ == "__main__":
    main()
