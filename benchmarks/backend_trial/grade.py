"""Grade a changed tasks backend with requests over HTTP.

python3 benchmarks/backend_trial/grade.py nave|python DIRECTORY [--old] prints one JSON object.
DIRECTORY holds main.nave or main.py. --old checks the unchanged behavior only, without a token argument.
"""
import contextlib
import http.client
import json
from pathlib import Path
import shutil
import sqlite3
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[2]
OLD_TABLE = "CREATE TABLE tasks (id INTEGER PRIMARY KEY AUTOINCREMENT, title TEXT NOT NULL, done INTEGER NOT NULL DEFAULT 0)"


class Server:
    def __init__(self, command, file, *token):
        self.process = subprocess.Popen([*command, "0", str(file), *token], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        line = self.process.stdout.readline()
        if not line.startswith("Listening on"):
            error = self.process.communicate(timeout=5)[1]
            raise RuntimeError(f"does not start: {line.strip()} {error.strip()[-300:]}")
        self.port = int(line.rsplit(":", 1)[1])

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.process.kill()
        self.process.communicate()

    def __call__(self, method, path, body=None, **headers):
        client = http.client.HTTPConnection("127.0.0.1", self.port, timeout=5)
        data = body if body is None or isinstance(body, str) else json.dumps(body)
        client.request(method, path, data and data.encode(), {"Connection": "close", **{k.replace("_", "-"): v for k, v in headers.items()}})
        answer = client.getresponse()
        text = answer.read()
        client.close()
        return answer.status, json.loads(text) if text else None, answer.headers


class Group:
    def __init__(self):
        self.total, self.failures = 0, []

    def same(self, what, actual, expected):
        self.total += 1
        if actual != expected:
            self.failures.append(f"{what}: {str(actual)[:160]} instead of {str(expected)[:160]}")

    def status(self, server, expected, method, path, body=None, **headers):
        answer = server(method, path, body, **headers)
        self.same(f"{method} {path} {str(body)[:60]} {headers or ''}", answer[0], expected)
        if expected >= 400:
            self.same(f"error text of {method} {path}", isinstance(answer[1], dict) and list(answer[1]) == ["error"], True)
        return answer


def titles(answer):
    return [task["title"] for task in answer[1]] if isinstance(answer[1], list) else answer[1]


def pick(task, *names):
    return {name: task.get(name) for name in names} if isinstance(task, dict) else task


def old(g, start):
    with start() as s:
        g.same("no tasks", s("GET", "/tasks")[:2], (200, []))
        made = s("POST", "/tasks", {"title": " \u00e9 \"x\"\n' "})
        g.same("added", (made[0], pick(made[1], "id", "title", "done"), made[2]["Location"]), (201, {"id": 1, "title": "\u00e9 \"x\"\n'", "done": False}, "/tasks/1"))
        s("POST", "/tasks", {"title": "b"})
        g.same("PUT done", pick(s("PUT", "/tasks/2", {"done": True})[1], "title", "done"), {"title": "b", "done": True})
        g.same("PUT title", pick(s("PUT", "/tasks/2", {"title": "c"})[1], "title", "done"), {"title": "c", "done": True})
        g.same("done=true", titles(s("GET", "/tasks?done=true")), ["c"])
        g.same("done=false", len(s("GET", "/tasks?done=false")[1]), 1)
        for status, *request in ((404, "GET", "/"), (404, "GET", "/tasks/9"), (404, "GET", "/tasks/x"), (404, "GET", "/tasks/1/2"), (400, "GET", "/tasks?done=maybe"),
                                 (400, "POST", "/tasks", "{"), (422, "POST", "/tasks", {}), (422, "POST", "/tasks", {"title": 5}), (422, "POST", "/tasks", {"title": " "}),
                                 (422, "POST", "/tasks", {"title": "x" * 201}), (422, "PUT", "/tasks/1", {"done": "yes"}), (404, "PUT", "/tasks/9", {"done": True})):
            g.status(s, status, *request)
        g.same("Allow of a task", g.status(s, 405, "PATCH", "/tasks/1", {})[2]["Allow"], "GET, PUT, DELETE")
        g.same("Allow of tasks", g.status(s, 405, "DELETE", "/tasks")[2]["Allow"], "GET, POST")
        g.same("deleted", s("DELETE", "/tasks/2")[:2], (204, None))
        g.status(s, 404, "DELETE", "/tasks/2")
        g.same("ids are not used again", s("POST", "/tasks", {"title": "d"})[1]["id"], 3)
    with start(keep=True) as s:
        g.same("after a restart", titles(s("GET", "/tasks")), ["\u00e9 \"x\"\n'", "d"])


def priority(g, start):
    with start(before=["a", "b"]) as s:
        g.same("old tasks", [t.get("priority") for t in s("GET", "/tasks")[1]], [2, 2])
        g.same("default", s("POST", "/tasks", {"title": "c"})[1].get("priority"), 2)
        g.same("given", s("POST", "/tasks", {"title": "d", "priority": 3})[1].get("priority"), 3)
        g.same("PUT", pick(s("PUT", "/tasks/1", {"priority": 1})[1], "title", "done", "priority"), {"title": "a", "done": False, "priority": 1})
        g.same("PUT without it", s("PUT", "/tasks/1", {"done": True})[1].get("priority"), 1)
        for bad in (0, 4, "2", 1.5, None, True, [1]):
            g.status(s, 422, "POST", "/tasks", {"title": "x", "priority": bad})
            g.status(s, 422, "PUT", "/tasks/1", {"title": "x", "priority": bad})
        g.same("unchanged", pick(s("GET", "/tasks/1")[1], "title", "priority"), {"title": "a", "priority": 1})
        g.same("nothing added", len(s("GET", "/tasks")[1]), 4)
    for _ in range(2):
        with start(keep=True) as s:
            g.same("after a restart", [t.get("priority") for t in s("GET", "/tasks")[1]], [1, 2, 2, 3])


def pages(g, start):
    with start(before=[f"t{i}" for i in range(1, 121)]) as s:
        for query, first, count in (("", 1, 50), ("?limit=100", 1, 100), ("?limit=10&offset=20", 21, 10), ("?offset=115", 116, 5), ("?offset=500", None, 0), ("?limit=1", 1, 1), ("?offset=0", 1, 50)):
            answer = s("GET", "/tasks" + query)
            g.same(f"page {query}", (answer[0], titles(answer), answer[2]["X-Total-Count"]), (200, [f"t{i}" for i in range(first, first + count)] if count else [], "120"))
        for query in ("limit=0", "limit=101", "limit=-1", "limit=x", "limit=", "limit=1.5", "offset=-1", "offset=x", "offset="):
            g.status(s, 400, "GET", "/tasks?" + query)
        s("PUT", "/tasks/7", {"done": True})
        s("PUT", "/tasks/70", {"done": True})
        answer = s("GET", "/tasks?done=true&limit=1&offset=1")
        g.same("page of a filter", (titles(answer), answer[2]["X-Total-Count"]), (["t70"], "2"))


def search(g, start):
    names = ["Buy TEA", "tea_pot", "100% tea", "100 cups", "\u00c9clair", "\u00e9clair", "a\\b", "it's", "x*y", "teaXpot"]
    with start(before=names) as s:
        for q, expected in (("tea", [0, 1, 2, 9]), ("TEA_", [1]), ("0%25", [2]), ("%25", [2]), ("_", [1]), ("%C3%A9cl", [5]), ("%C3%89CL", [4]), ("%5C", [6]), ("it%27s", [7]), ("*", [8]), ("", range(10)), ("zzz", []), ("buy+t", [0])):
            answer = s("GET", "/tasks?q=" + q)
            g.same(f"q={q}", (titles(answer), answer[2]["X-Total-Count"]), ([names[i] for i in expected], str(len(expected))))
        s("PUT", "/tasks/2", {"done": True})
        answer = s("GET", "/tasks?q=tea&done=false&limit=2&offset=1")
        g.same("with other filters", (titles(answer), answer[2]["X-Total-Count"]), (["100% tea", "teaXpot"], "3"))
        g.same("after changes", titles(s("GET", "/tasks?done=true&q=TEA")), ["tea_pot"])


def tags(g, start):
    with start(before=["old"]) as s:
        g.same("old task", s("GET", "/tasks/1")[1].get("tags"), [])
        g.same("default", s("POST", "/tasks", {"title": "a"})[1].get("tags"), [])
        g.same("sorted", s("POST", "/tasks", {"title": "b", "tags": ["work", "a-1", "work", "home"]})[1].get("tags"), ["a-1", "home", "work"])
        g.same("stored", s("GET", "/tasks/3")[1].get("tags"), ["a-1", "home", "work"])
        g.same("in a list", [t.get("tags") for t in s("GET", "/tasks")[1]], [[], [], ["a-1", "home", "work"]])
        g.same("PUT", s("PUT", "/tasks/3", {"tags": ["home", "z"]})[1].get("tags"), ["home", "z"])
        g.same("PUT without them", pick(s("PUT", "/tasks/3", {"done": True})[1], "tags", "done"), {"tags": ["home", "z"], "done": True})
        s("PUT", "/tasks/2", {"tags": ["home"]})
        answer = s("GET", "/tasks?tag=home")
        g.same("filter", (titles(answer), answer[2]["X-Total-Count"], [t.get("tags") for t in answer[1]]), (["a", "b"], "2", [["home"], ["home", "z"]]))
        g.same("all filters", titles(s("GET", "/tasks?tag=home&done=true&q=B&limit=5")), ["b"])
        g.same("whole tags only", titles(s("GET", "/tasks?tag=hom")), [])
        for bad in ("home", ["A"], [""], ["x" * 21], ["a b"], [5], [None], ["\u00e9"], [f"t{i}" for i in range(11)], None, ["ok", "no_"], {"a": "b"}):
            g.status(s, 422, "POST", "/tasks", {"title": "x", "tags": bad})
            g.status(s, 422, "PUT", "/tasks/3", {"title": "x", "tags": bad})
        g.same("unchanged", pick(s("GET", "/tasks/3")[1], "title", "tags"), {"title": "b", "tags": ["home", "z"]})
        g.same("nothing added", s("GET", "/tasks")[2]["X-Total-Count"], "3")
        g.same("ten with duplicates", s("PUT", "/tasks/1", {"tags": [f"t{i % 10}" for i in range(20)]})[1].get("tags"), [f"t{i}" for i in range(10)])
        g.same("emptied", s("PUT", "/tasks/1", {"tags": []})[1].get("tags"), [])
    with start(keep=True) as s:
        g.same("after a restart", [t.get("tags") for t in s("GET", "/tasks")[1]], [[], ["home"], ["home", "z"]])
        g.same("deleted", (s("DELETE", "/tasks/3")[0], titles(s("GET", "/tasks?tag=z"))), (204, []))


def completing(g, start):
    with start(before=["a", "b", "c", "d"]) as s:
        s("PUT", "/tasks/1", {"done": True})
        for body in ({"ids": [2, 9]}, {"ids": [9, 2]}, {"ids": [3, 2, -1]}):
            g.status(s, 404, "POST", "/tasks/complete", body)
        g.same("none changed", len(s("GET", "/tasks?done=true")[1]), 1)
        g.same("changed", s("POST", "/tasks/complete", {"ids": [1, 2, 2, 3]})[:2], (200, {"changed": 2}))
        g.same("done", titles(s("GET", "/tasks?done=true")), ["a", "b", "c"])
        g.same("again", s("POST", "/tasks/complete", {"ids": [1, 2]})[:2], (200, {"changed": 0}))
        for bad in ({}, {"ids": []}, {"ids": 4}, {"ids": ["4"]}, {"ids": [4, True]}, {"ids": [4, 1.5]}, {"ids": [4] * 101}, [4], {"ids": None}):
            g.status(s, 422, "POST", "/tasks/complete", bad)
        g.status(s, 400, "POST", "/tasks/complete", "{")
        g.same("still open", titles(s("GET", "/tasks?done=false")), ["d"])
        for method in ("GET", "PUT", "DELETE"):
            g.same(f"Allow for {method}", g.status(s, 405, method, "/tasks/complete", {} if method == "PUT" else None)[2]["Allow"], "POST")
        g.same("100 ids", s("POST", "/tasks/complete", {"ids": [4] * 100})[:2], (200, {"changed": 1}))


def access(g, start):
    with start("s3cret x") as s:
        for headers in ({}, {"Authorization": "Bearer wrong"}, {"Authorization": "s3cret x"}, {"Authorization": "Bearer s3cret"}, {"Authorization": "Bearer S3CRET X"}, {"Authorization": "Bearer s3cret xy"}, {"Authorization": "Basic s3cret x"}):
            for method, path, body in (("GET", "/tasks", None), ("POST", "/tasks", {"title": "x"})):
                g.same(f"challenge for {headers}", g.status(s, 401, method, path, body, **headers)[2]["WWW-Authenticate"], "Bearer")
        for method, path, body in (("GET", "/nothing", None), ("POST", "/tasks", "{"), ("PATCH", "/tasks", None), ("GET", "/stats", None), ("GET", "/tasks/9", None), ("POST", "/tasks/complete", {})):
            g.same(f"challenge for {path}", g.status(s, 401, method, path, body)[2]["WWW-Authenticate"], "Bearer")
        good = {"Authorization": "Bearer s3cret x"}
        g.same("nothing added", s("GET", "/tasks", **good)[:2], (200, []))
        g.same("allowed", s("POST", "/tasks", {"title": "x"}, **good)[0], 201)
        g.status(s, 404, "GET", "/nothing", **good)
    with start("") as s:
        g.same("no token", s("GET", "/tasks")[0], 200)
        g.same("a header without need", s("GET", "/tasks", Authorization="Bearer x")[0], 200)


def versions(g, start):
    with start(before=["a", "b"]) as s:
        seen = lambda answer: (answer[0], answer[1].get("version") if isinstance(answer[1], dict) else None, answer[2]["ETag"])
        g.same("old task", seen(s("GET", "/tasks/1")), (200, 1, '"1"'))
        g.same("new task", seen(s("POST", "/tasks", {"title": "c", "tags": ["x", "y"], "priority": 3})), (201, 1, '"1"'))
        for body, version in (({"title": "d"}, 2), ({"title": "d"}, 2), ({}, 2), ({"done": False, "priority": 3, "tags": ["y", "x", "x"]}, 2), ({"tags": ["x"]}, 3), ({"priority": 1}, 4), ({"done": True, "title": "e", "tags": []}, 5)):
            g.same(f"PUT {body}", seen(s("PUT", "/tasks/3", body)), (200, version, f'"{version}"'))
        g.same("stored", seen(s("GET", "/tasks/3")), (200, 5, '"5"'))
        g.same("in a list", [t.get("version") for t in s("GET", "/tasks")[1]], [1, 1, 5])
        s("POST", "/tasks/complete", {"ids": [2, 2, 3]})
        g.same("completed", [t.get("version") for t in s("GET", "/tasks")[1]], [1, 2, 5])
        for value in ('"4"', "5", '"55"', '""'):
            g.status(s, 412, "PUT", "/tasks/3", {"title": "no"}, If_Match=value)
            g.status(s, 412, "DELETE", "/tasks/3", If_Match=value)
        g.same("unchanged", pick(s("GET", "/tasks/3")[1], "title", "version"), {"title": "e", "version": 5})
        g.same("match", seen(s("PUT", "/tasks/3", {"title": "f"}, If_Match='"5"')), (200, 6, '"6"'))
        g.status(s, 404, "PUT", "/tasks/9", {"title": "f"}, If_Match='"1"')
        g.same("DELETE", s("DELETE", "/tasks/3", If_Match='"6"')[0], 204)
        g.same("refused title", s("PUT", "/tasks/2", {"title": " ", "done": False})[0], 422)
    with start(keep=True) as s:
        g.same("after a restart", [t.get("version") for t in s("GET", "/tasks")[1]], [1, 2])


def statistics(g, start):
    with start() as s:
        g.same("empty", s("GET", "/stats")[:2], (200, {"total": 0, "done": 0, "by_priority": {"1": 0, "2": 0, "3": 0}, "tags": {}}))
    with start(before=["a", "b"]) as s:
        s("POST", "/tasks", {"title": "c", "priority": 3, "tags": ["home", "x"]})
        s("POST", "/tasks", {"title": "d", "tags": ["home"]})
        s("POST", "/tasks/complete", {"ids": [1, 3]})
        g.same("counted", s("GET", "/stats")[:2], (200, {"total": 4, "done": 2, "by_priority": {"1": 0, "2": 3, "3": 1}, "tags": {"home": 2, "x": 1}}))
        s("DELETE", "/tasks/3")
        g.same("after a deletion", s("GET", "/stats")[:2], (200, {"total": 3, "done": 1, "by_priority": {"1": 0, "2": 3, "3": 0}, "tags": {"home": 1}}))
        g.same("HEAD", s("HEAD", "/stats")[:2], (200, None))
        g.same("Allow", g.status(s, 405, "POST", "/stats", {})[2]["Allow"], "GET")
        g.status(s, 404, "GET", "/stats/x")


GROUPS = {"before": old, "1 priority": priority, "2 pages": pages, "3 search": search, "4 tags": tags, "5 completing": completing, "6 access": access, "7 versions": versions, "8 statistics": statistics}


def grade(language, directory, only_old=False):
    with tempfile.TemporaryDirectory() as place:
        place = Path(place)
        if language == "nave":
            (place / "std").symlink_to(root / "std")
            shutil.copytree(directory, place / "app/backend")
            build = subprocess.run([root / "build/nave", "build", place / "app/backend/main.nave", "-o", place / "server"], capture_output=True, text=True)
            if build.returncode:
                return {"passed": [], "problem": build.stderr.replace(f"{place}/app/backend/", "")[:1500]}
            command = [place / "server"]
        else:
            shutil.copytree(directory, place / "app")
            command = [sys.executable, place / "app/main.py"]
        file = place / "tasks.db"

        def start(token="", before=None, keep=False):
            if not keep:
                for old_file in place.glob("tasks.db*"):
                    old_file.unlink()
            if before is not None:
                with contextlib.closing(sqlite3.connect(file)) as database, database:
                    database.execute(OLD_TABLE)
                    database.executemany("INSERT INTO tasks (title) VALUES (?)", [(title,) for title in before])
            return Server(command, file, *([] if only_old else [token]))

        result = {"passed": [], "failed": {}, "checks": 0, "checks_passed": 0}
        for name, check in GROUPS.items():
            if only_old and name != "before":
                continue
            group = Group()
            try:
                check(group, start)
            except Exception as error:
                group.total += 1
                group.failures.append(f"stopped: {type(error).__name__}: {error}")
            result["checks"] += group.total
            result["checks_passed"] += group.total - len(group.failures)
            if group.failures:
                result["failed"][name] = group.failures[:12]
            else:
                result["passed"].append(name)
        return result


if __name__ == "__main__":
    print(json.dumps(grade(sys.argv[1], Path(sys.argv[2]).resolve(), "--old" in sys.argv), indent=2, ensure_ascii=False))
