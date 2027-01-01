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

    def __getattr__(self, name):
        # The server looks up do_METHOD and answers 501 when there is none. A request without
        # the token must get 401 instead, and some paths answer 405 to every method.
        if name.startswith("do_") and routes.takes_any_method(self.path.partition("?")[0], self.headers, self.server.token):
            return self.answer
        raise AttributeError(name)

    def answer(self):
        path, _, query = self.path.partition("?")
        try:
            length = int(self.headers.get("Content-Length", 0))
        except ValueError:
            if routes.authorized(self.headers, self.server.token):
                raise
            # The end of this request is unknown, so nothing more can be read after it.
            length, self.close_connection = 0, True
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
    port, path, token = int(sys.argv[1]), sys.argv[2], sys.argv[3]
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
