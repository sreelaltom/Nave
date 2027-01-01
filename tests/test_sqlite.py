"""The SQLite library compared with Python's sqlite3 module, on both backends."""
import contextlib
import json
import os
from pathlib import Path
import random
import signal
import sqlite3
import subprocess
import tempfile
import time
import unittest

root = Path(__file__).resolve().parents[1]
nave = root / "build/nave"

# Runs each line {"do": "run", "sql": "...", "values": [["int", "1"]]} and prints one line for it.
RUNNER = """
import "std/encoding.nave" as encoding
import "std/fs.nave" as fs
import "std/io.nave" as io
import "std/json.nave" as json
import "std/sqlite.nave" as sqlite
import "std/text.nave" as text

unit ToValue
    document: json.Document
    position: Int
    out sqlite.Value
    let parts = json.Children(document, position)
    let kind = document.nodes[parts[0]].value
    let value = document.nodes[parts[1]].value
    if kind == "int"
        => sqlite.OfInt(text.ParseInt(value).value)
    else if kind == "decimal"
        => sqlite.OfDecimal(text.ParseDecimal(value).value)
    else if kind == "text"
        => sqlite.OfText(value)
    else if kind == "bytes"
        => sqlite.OfBytes(encoding.FromHex(value).value)
    else if kind == "bool"
        => sqlite.OfBool(value == "true")
    end
    => sqlite.Null()
end

unit Show
    row: sqlite.Row
    column: Text
    out Text
    let kind = sqlite.ValueOf(row, column).kind
    var value = ""
    if kind == "int"
        set value = toText(sqlite.IntOf(row, column).value)
    else if kind == "decimal"
        set value = toText(sqlite.DecimalOf(row, column).value)
    else if kind == "text"
        set value = sqlite.TextOf(row, column).value
    else if kind == "bytes"
        set value = encoding.ToHex(sqlite.BytesOf(row, column).value)
    end
    => json.Array([json.Quote(column), json.Quote(kind), json.Quote(value)])
end

unit Rows
    rows: sqlite.ResultRows
    out Text
    if not rows.ok
        => json.Quote("error: " + rows.error)
    end
    var shown = List[Text]()
    for row in rows.value
        var cells = List[Text]()
        for column in row.columns
            set cells = append(cells, Show(row, column))
        end
        set shown = append(shown, json.Array(cells))
    end
    => json.Array(shown)
end

unit One
    database: sqlite.Database
    line: Text
    uses files
    out Text
    let document = json.Parse(line).value
    let action = json.TextAt(document, "do").value
    let sql = json.TextAt(document, "sql").value
    var values = List[sqlite.Value]()
    for position in json.Children(document, json.Find(document, "values").value)
        set values = append(values, ToValue(document, position))
    end
    if action == "query"
        => Rows(sqlite.Query(database, sql, values))
    else if action == "script"
        let done = sqlite.Script(database, sql)
        if not done.ok
            => json.Quote("error: " + done.error)
        end
        => "true"
    else if action == "last"
        => toText(sqlite.LastId(database))
    end
    let changed = sqlite.Run(database, sql, values)
    if not changed.ok
        => json.Quote("error: " + changed.error)
    end
    => toText(changed.value)
end

unit Main
    path: Text
    lines: Text
    uses console, files
    out Text
    let database = sqlite.Open(path)
    if not database.ok
        => "error: " + database.error
    end
    let input = fs.Read(lines)
    for line in text.Lines(input.value)
        let result = One(database.value, line)
        do io.WriteLine(result)
    end
    let first = sqlite.Close(database.value)
    let second = sqlite.Close(database.value)
    => toText(first) + " " + toText(second)
end
"""

LIMITS = """
import "std/sqlite.nave" as sqlite

unit Fill
    databases: List[sqlite.Database]
    uses files
    out Text
    let next = sqlite.Open(":memory:")
    if next.ok
        => Fill(append(databases, next.value))
    end
    do sqlite.Close(databases[3])
    let again = sqlite.Open(":memory:")
    let old = sqlite.Script(databases[3], "SELECT 1")
    let other = sqlite.Script(databases[4], "SELECT 1")
    => toText(size(databases)) + next.error + "|" + toText(again.ok) + "|" + old.error + "|" + toText(other.ok)
end

unit Main
    uses files
    out Text
    => Fill(List[sqlite.Database]())
end
"""

# Writes numbers in pairs until it is killed.
WRITER = """
import "std/io.nave" as io
import "std/sqlite.nave" as sqlite

unit Step
    database: sqlite.Database
    n: Int
    uses console, files
    out Text
    let begun = sqlite.Script(database, "BEGIN IMMEDIATE")
    let first = sqlite.Run(database, "INSERT INTO pairs VALUES (?)", [sqlite.OfInt(n)])
    let second = sqlite.Run(database, "INSERT INTO pairs VALUES (?)", [sqlite.OfInt(n)])
    let ended = sqlite.Script(database, "COMMIT")
    if not (begun.ok and first.ok and second.ok and ended.ok)
        => begun.error + first.error + second.error + ended.error
    end
    do io.WriteLine(toText(n))
    => Step(database, n + 1)
end

unit Main
    path: Text
    uses console, files
    out Text
    let database = sqlite.Open(path)
    let made = sqlite.Script(database.value, "CREATE TABLE IF NOT EXISTS pairs (n INTEGER)")
    => Step(database.value, 0)
end
"""

BUILD = Path()


def setUpModule():
    global BUILD
    directory = tempfile.TemporaryDirectory()
    unittest.addModuleCleanup(directory.cleanup)
    BUILD = Path(directory.name)
    (BUILD / "std").symlink_to(root / "std")
    jobs = []
    for name, source in {"runner": RUNNER, "limits": LIMITS, "writer": WRITER}.items():
        (BUILD / f"{name}.nave").write_text(source)
        for backend in ("native", "c"):
            jobs.append(subprocess.Popen([nave, "build", BUILD / f"{name}.nave", "--backend", backend, "-o", BUILD / f"{name}.{backend}"]))
    if any([job.wait() for job in jobs]):
        raise AssertionError("a test program does not compile")


def both(test):
    def run(self):
        for backend in ("native", "c"):
            with self.subTest(backend=backend), tempfile.TemporaryDirectory() as directory:
                self.dir = Path(directory)
                self.file = self.dir / "data.db"
                test(self, backend)
    return run


def value(item):
    if item is None:
        return ["null", ""]
    if isinstance(item, bytes):
        return ["bytes", item.hex()]
    return ["int", str(item)] if isinstance(item, int) else ["decimal", repr(item)] if isinstance(item, float) else ["text", item]


@unittest.skipUnless(nave.exists(), "build the compiler with make first")
class SqliteTests(unittest.TestCase):
    def work(self, backend, lines, path=None, **environment):
        """Run (action, sql, values) steps and give the result of each."""
        steps = self.dir / "steps"
        steps.write_text("\n".join(json.dumps({"do": step[0], "sql": step[1], "values": [value(v) for v in (step[2] if len(step) > 2 else ())]}) for step in lines))
        done = subprocess.run([BUILD / f"runner.{backend}", path or self.file, steps], capture_output=True, text=True, timeout=60, env={**os.environ, **environment})
        self.assertEqual((done.returncode, done.stderr), (0, ""))
        if done.stdout.startswith("error: "):
            return done.stdout.strip()
        self.assertTrue(done.stdout.endswith("true false\n"), done.stdout[-100:])
        return [json.loads(line) for line in done.stdout.split("\n")[:-2]]

    @both
    def test_values(self, backend):
        """Values keep their kind and content in both directions."""
        draw = random.Random(11)
        characters = "ab'\"%;-\\\n\t\r?\u00e9\u20ac\U0001f600"
        items = [0, -1, 2**63 - 1, -2**63, 2**53 + 1, 0.0, -0.5, 1e300, 5e-324, 0.1, 1.0, float("inf"), "", "x", "'; DROP TABLE t; --", "1", "NULL", b"", b"\x00", bytes(range(256)), None, "long" * 20000]
        for _ in range(150):
            items.append(draw.choice([lambda: draw.getrandbits(64) - 2**63, lambda: draw.uniform(-1e6, 1e6), lambda: "".join(draw.choice(characters) for _ in range(draw.randint(0, 20))),
                                      lambda: draw.randbytes(draw.randint(0, 20)), lambda: None])())
        # Infinity has no JSON text here, so SQL makes it.
        items.remove(float("inf"))
        rows = [[i, a, b] for i, (a, b) in enumerate(zip(items, reversed(items)))]
        with contextlib.closing(sqlite3.connect(self.file)) as other, other:
            other.execute("CREATE TABLE t (i INTEGER PRIMARY KEY, a, b)")
            other.executemany("INSERT INTO t VALUES (?, ?, ?)", rows)
            other.execute("CREATE TABLE u (i INTEGER PRIMARY KEY, a, b)")
        results = self.work(backend, [("query", "SELECT * FROM t ORDER BY i")] + [("run", "INSERT INTO u VALUES (?, ?, ?)", row) for row in rows])
        self.assertEqual(results[1:], [1] * len(rows))
        plain = lambda cell: [cell[0], float(cell[1])] if cell[0] == "decimal" else cell
        self.assertEqual([[plain(cell[1:]) for cell in row] for row in results[0]], [[plain(value(v)) for v in row] for row in rows])
        self.assertEqual([[cell[0] for cell in results[0][0]]], [["i", "a", "b"]])
        with contextlib.closing(sqlite3.connect(self.file)) as other:
            stored = other.execute("SELECT * FROM u ORDER BY i").fetchall()
            self.assertEqual([list(row) for row in stored], rows)
            self.assertEqual([[type(v) for v in row] for row in stored], [[type(v) for v in row] for row in rows])

    @both
    def test_statements(self, backend):
        script, run, query = "script", "run", "query"
        steps = [
            (script, "CREATE TABLE a (id INTEGER PRIMARY KEY, n INTEGER UNIQUE); CREATE TABLE b (a INTEGER REFERENCES a (id) ON DELETE CASCADE)", True),
            (run, "INSERT INTO a (n) VALUES (?), (?), (?)", [1, 2, 3], 3), ("last", "", 3), (run, "UPDATE a SET n = n + 10 WHERE n > ?", [1], 2),
            (run, "CREATE TABLE c (x)", 0), (run, "UPDATE a SET n = 0 WHERE n = 99", 0), (run, "SELECT * FROM a", 0), (run, "PRAGMA user_version = 7", 0),
            (query, "PRAGMA user_version", [[["user_version", "int", "7"]]]), (query, "SELECT id FROM a WHERE n > 99", []),
            (run, "INSERT INTO a (n) VALUES (?)", [1], "error: UNIQUE constraint failed: a.n"), (run, "INSERT INTO b VALUES (9)", "error: FOREIGN KEY constraint failed"),
            (run, "INSERT INTO b VALUES (1)", 1), (run, "DELETE FROM a WHERE id = 1", 1), (query, "SELECT count(*) AS c FROM b", [[["c", "int", "0"]]]),
            (script, "BEGIN; DELETE FROM a; nonsense", 'error: near "nonsense": syntax error'), (query, "SELECT count(*) AS c FROM a", [[["c", "int", "0"]]]),
            (script, "ROLLBACK", True), (query, "SELECT count(*) AS c FROM a", [[["c", "int", "2"]]]), (script, "COMMIT", "error: cannot commit - no transaction is active"),
            (query, "SELECT ?2 AS x, ?1 AS y", [1, 2], [[["x", "int", "2"], ["y", "int", "1"]]]), (query, "SELECT :n AS x, :n AS y", [5], [[["x", "int", "5"], ["y", "int", "5"]]]),
            (query, "SELECT ?", "error: the statement needs 1 values, not 0"), (query, "SELECT 1", [1], "error: the statement needs 0 values, not 1"),
            (query, "", "error: there is no SQL statement"), (query, "-- only this", "error: there is no SQL statement"), (run, "SELECT 1; DELETE FROM a", "error: only one SQL statement can run at a time"),
            (query, "SELECT 1 AS x; /* end */ -- x\n ;", [[["x", "int", "1"]]]), (query, "SELECT * FROM missing", "error: no such table: missing"),
            (query, "SELECT abs(-9223372036854775807 - 1)", "error: integer overflow"), (query, "SELECT CAST(x'ff41' AS TEXT) AS x, CAST(x'4100' AS TEXT) AS y", [[["x", "bytes", "ff41"], ["y", "bytes", "4100"]]]),
            (query, "SELECT 1 AS x UNION ALL SELECT abs(-9223372036854775807 - 1)", "error: integer overflow"),
            (query, "INSERT INTO c VALUES (1), (2) RETURNING x", [[["x", "int", "1"]], [["x", "int", "2"]]]),
            (query, "SELECT \u00e9", "error: no such column: \u00e9"), (query, "SELECT " + "\u20ac" * 400, None),
            (query, "SELECT count(*) AS c FROM a", [[["c", "int", "2"]]]),
        ]
        results = self.work(backend, [step[:-1] for step in steps])
        for step, result in zip(steps, results):
            if step[-1] is not None:
                self.assertEqual(result, step[-1], step[:-1])
            else:
                self.assertTrue(result.startswith("error: no such column: \u20ac"), result)

    @both
    def test_repeated_statements(self, backend):
        """Statements are kept prepared. They follow changes of the table and forget their values."""
        every, count = ("query", "SELECT * FROM t"), ("query", "SELECT count(*) AS c FROM t WHERE a = ?", [1])
        steps = [("script", "CREATE TABLE t (a)"), ("run", "INSERT INTO t VALUES (?)", [1]), every, ("script", "ALTER TABLE t ADD COLUMN b DEFAULT 5"), every, count,
                 ("run", "INSERT INTO t VALUES (?)", [1]), count, ("script", "DROP TABLE t"), every, ("script", "CREATE TABLE t (z, a); INSERT INTO t VALUES (1, 2)"), every, count,
                 ("run", "INSERT INTO t VALUES (?, ?)", [None, "x"]), ("run", "INSERT INTO t VALUES (?, ?)", [3, 4]), every]
        a, b = ["a", "int", "1"], ["b", "int", "5"]
        one = lambda n: [[["c", "int", str(n)]]]
        results = self.work(backend, steps)
        self.assertEqual(results, [True, 1, [[a]], True, [[a, b]], one(1), "error: table t has 2 columns but 1 values were supplied", one(1), True, "error: no such table: t", True,
                                   [[["z", "int", "1"], ["a", "int", "2"]]], one(0), 1, 1,
                                   [[["z", "int", "1"], ["a", "int", "2"]], [["z", "null", ""], ["a", "text", "x"]], [["z", "int", "3"], ["a", "int", "4"]]]])
        # More statements than are kept, in random order.
        draw = random.Random(2)
        numbers = [draw.choice((draw.randrange(5), draw.randrange(40))) for _ in range(400)]
        results = self.work(backend, [("query", f"SELECT {n} + ? AS x", [i]) for i, n in enumerate(numbers)])
        self.assertEqual(results, [[[["x", "int", str(n + i)]]] for i, n in enumerate(numbers)])

    @both
    def test_other_encodings(self, backend):
        with contextlib.closing(sqlite3.connect(self.file)) as other, other:
            other.execute("PRAGMA encoding = 'UTF-16le'")
            other.execute("CREATE TABLE t (a)")
            other.execute("INSERT INTO t VALUES ('\u00e9\U0001f600')")
        self.assertEqual(self.work(backend, [("query", "SELECT a FROM t"), ("query", "SELECT count(*) AS c FROM t WHERE a = ?", ["\u00e9\U0001f600"])]),
                         [[[["a", "text", "\u00e9\U0001f600"]]], [[["c", "int", "1"]]]])

    @both
    def test_failures(self, backend):
        self.assertEqual(self.work(backend, [], path=self.dir), f"error: {self.dir}: unable to open database file")
        self.assertEqual(self.work(backend, [], path="/missing/x"), "error: /missing/x: unable to open database file")
        (self.dir / "other").write_text("x" * 5000)
        self.assertEqual(self.work(backend, [], path=self.dir / "other"), f"error: {self.dir}/other: file is not a database")
        full = self.work(backend, [("script", "CREATE TABLE t (a); PRAGMA max_page_count = 10"), ("run", "INSERT INTO t VALUES (zeroblob(?))", [100000]), ("query", "SELECT * FROM t")])
        self.assertEqual(full, [True, "error: database or disk is full", []])
        self.file.chmod(0o444)
        if os.geteuid():
            self.assertEqual(self.work(backend, [("run", "INSERT INTO t VALUES (1)"), ("query", "SELECT * FROM t")]), ["error: attempt to write a readonly database", []])
        # Without the library there is a message and other programs still run.
        libraries = self.dir / "libraries"
        libraries.mkdir()
        (libraries / "libsqlite3.so.0").write_text("")
        self.assertEqual(self.work(backend, [], LD_LIBRARY_PATH=str(libraries)), f"error: {self.file}: the SQLite library libsqlite3.so.0 is not installed")
        done = subprocess.run([BUILD / f"limits.{backend}"], capture_output=True, text=True, timeout=20)
        self.assertEqual(done.stdout, "16:memory:: too many open databases|true|database is not open|true\n")

    @both
    def test_locks(self, backend):
        """A statement waits for another program, and gives up after five seconds."""
        self.work(backend, [("script", "CREATE TABLE t (a)")])
        with contextlib.closing(sqlite3.connect(self.file, isolation_level=None)) as other:
            other.execute("BEGIN EXCLUSIVE")
            start = time.monotonic()
            # Opening reads the file, so it waits too.
            self.assertEqual(self.work(backend, []), f"error: {self.file}: database is locked")
            self.assertTrue(4.5 < time.monotonic() - start < 9)
            other.execute("ROLLBACK")
            other.execute("BEGIN IMMEDIATE")
            steps = self.dir / "steps"
            steps.write_text(json.dumps({"do": "run", "sql": "INSERT INTO t VALUES (1)", "values": []}))
            waiting = subprocess.Popen([BUILD / f"runner.{backend}", self.file, steps], stdout=subprocess.PIPE, text=True)
            time.sleep(0.5)
            self.assertIsNone(waiting.poll())
            other.execute("COMMIT")
            self.assertEqual(waiting.communicate(timeout=20)[0], "1\ntrue false\n")

    @both
    def test_killed_writer(self, backend):
        """What was reported as stored is there after the process is killed, and no transaction is half done."""
        seen = -1
        for delay in (0.02, 0.05, 0.1, 0.15):
            self.file.unlink(missing_ok=True)
            writer = subprocess.Popen([BUILD / f"writer.{backend}", self.file], stdout=subprocess.PIPE, text=True)
            self.assertEqual(writer.stdout.readline(), "0\n")
            time.sleep(delay)
            writer.send_signal(signal.SIGKILL)
            lines = ("0\n" + writer.communicate()[0]).split("\n")
            seen = int(lines[-2])
            with contextlib.closing(sqlite3.connect(self.file)) as other:
                self.assertEqual(other.execute("PRAGMA integrity_check").fetchone(), ("ok",))
                pairs = other.execute("SELECT n, count(*) FROM pairs GROUP BY n ORDER BY n").fetchall()
            self.assertEqual({count for _, count in pairs}, {2})
            self.assertIn(len(pairs), (seen + 1, seen + 2))

    @both
    def test_collection_under_stress(self, backend):
        rows = [[i, "text %d " % i * 5, None] for i in range(40)]
        results = self.work(backend, [("script", "CREATE TABLE t (a, b, c)")] + [("run", "INSERT INTO t VALUES (?, ?, ?)", row) for row in rows] +
                            [("query", "SELECT * FROM t ORDER BY a")], NAVE_GC_STRESS="3")
        self.assertEqual([[cell[1:] for cell in row] for row in results[-1]], [[value(v) for v in row] for row in rows])


if __name__ == "__main__":
    unittest.main()
