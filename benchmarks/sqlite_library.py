"""Compare std.sqlite with Python's sqlite3 module on the same statements. Takes a few seconds."""
import json
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile
import time

root = Path(__file__).resolve().parents[1]
RUNS = 5
NAVE = """import "std/sqlite.nave" as sqlite
import "std/collections.nave" as items

unit Main
    path: Text
    uses files
    out Int
    let database = sqlite.Open(path).value
    let begun = sqlite.Script(database, "CREATE TABLE t (id INTEGER PRIMARY KEY, name TEXT, price REAL); BEGIN")
    for n in items.RangeInt(0, 100000)
        let added = sqlite.Run(database, "INSERT INTO t (name, price) VALUES (?, ?)", [sqlite.OfText("item " + toText(n)), sqlite.OfDecimal(n)])
    end
    let ended = sqlite.Script(database, "COMMIT")
    var total = 0
    for n in items.RangeInt(1, 100001)
        let rows = sqlite.Query(database, "SELECT name FROM t WHERE id = ?", [sqlite.OfInt(n)])
        set total = total + size(sqlite.TextOf(rows.value[0], "name").value)
    end
    let all = sqlite.Query(database, "SELECT id, name, price FROM t", List[sqlite.Value]())
    for row in all.value
        set total = total + sqlite.IntOf(row, "id").value
    end
    => total
end
"""
PYTHON = """import sqlite3, sys
database = sqlite3.connect(sys.argv[1], isolation_level=None)
database.executescript("CREATE TABLE t (id INTEGER PRIMARY KEY, name TEXT, price REAL); BEGIN")
for n in range(100000):
    database.execute("INSERT INTO t (name, price) VALUES (?, ?)", ("item " + str(n), float(n)))
database.execute("COMMIT")
total = 0
for n in range(1, 100001):
    total += len(database.execute("SELECT name FROM t WHERE id = ?", (n,)).fetchall()[0][0])
for row in database.execute("SELECT id, name, price FROM t").fetchall():
    total += row[0]
print(total)
"""
with tempfile.TemporaryDirectory() as directory:
    folder = Path(directory)
    (folder / "std").symlink_to(root / "std")
    (folder / "main.nave").write_text(NAVE)
    (folder / "main.py").write_text(PYTHON)
    commands = {"python": [sys.executable, folder / "main.py"]}
    for backend in ("native", "c"):
        subprocess.run([root / "build/nave", "build", folder / "main.nave", "--backend", backend, "-o", folder / backend], check=True)
        commands[backend] = [folder / backend]
    times, memory, answers = {name: [] for name in commands}, {}, set()
    for _ in range(RUNS):
        for name, command in commands.items():
            (folder / "data.db").unlink(missing_ok=True)
            start = time.perf_counter()
            done = subprocess.run(["/usr/bin/time", "-f", "%M", *command, folder / "data.db"], capture_output=True, text=True, check=True)
            times[name].append((time.perf_counter() - start) * 1000)
            memory[name] = int(done.stderr)
            answers.add(done.stdout)
    assert len(answers) == 1, answers
    print(json.dumps({"runs": RUNS, "work": "100,000 inserts in one transaction, 100,000 single lookups, one query for all rows",
                      **{name: {"median_ms": round(statistics.median(times[name])), "peak_kb": memory[name]} for name in commands}}, indent=2))
