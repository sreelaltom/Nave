import hmac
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

    def authorized(self):
        """True when no token is set, or when the header Authorization is Bearer with the token."""
        if not self.server.token:
            return True
        given = self.headers.get("Authorization", "").encode("latin-1", "replace")
        return hmac.compare_digest(given, ("Bearer " + self.server.token).encode("utf-8"))

    def unauthorized(self):
        return routes.Response(401, {"error": "a valid token is needed"}, {"WWW-Authenticate": "Bearer"})

    def answer(self):
        length = int(self.headers.get("Content-Length", 0))
        body = self.rfile.read(length)
        if not self.authorized():
            response = self.unauthorized()
        else:
            path, _, query = self.path.partition("?")
            request = routes.Request(self.command, path, query, self.headers, body)
            try:
                response = routes.route(request, self.server.database)
            except sqlite3.Error:
                # The reason stays on the server, as it can reveal paths and table names.
                response = routes.problem(500, "the database does not work")
        self.reply(response)

    def reply(self, response):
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

    def send_error(self, code, message=None, explain=None):
        """Answers 401 instead of an error page to a request without the token, even one the server cannot read."""
        if self.server.token and getattr(self, "headers", None) is not None and not self.authorized():
            self.close_connection = True  # The body of this request is not read.
            self.reply(self.unauthorized())
            return
        super().send_error(code, message, explain)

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
