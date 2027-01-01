import http.server
import json
import sqlite3
import sys

import routes
import tasks as store

# Other methods get 501, except on the paths where routes.takes_any_method() says otherwise.
METHODS = ("GET", "HEAD", "POST", "PUT", "PATCH", "DELETE")


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    timeout = 1

    def log_message(self, *arguments):
        pass

    def answer(self):
        length = int(self.headers.get("Content-Length", 0))
        path, _, query = self.path.partition("?")
        # A client can send UTF-8 in the query without percent-encoding it.
        query = query.encode("latin-1").decode("utf-8", "replace")
        request = routes.Request(self.command, path, query, self.headers, self.rfile.read(length))
        try:
            if not routes.authorized(request, self.server.token):
                response = routes.unauthorized()
            elif self.command not in METHODS and not routes.takes_any_method(path):
                self.send_error(501, f"Unsupported method ({self.command!r})")
                return
            else:
                response = routes.route(request, self.server.database)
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

    def __getattr__(self, name):
        # Every method comes to answer(), so that none gets past the check of the token.
        if name.startswith("do_"):
            return self.answer
        raise AttributeError(name)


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
