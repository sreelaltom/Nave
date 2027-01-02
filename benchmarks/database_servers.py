"""Time std.postgres and std.mysql with real servers, next to the command-line client of each server. Takes about a minute.

It starts its own servers in a temporary directory and stops them again. A server that is not installed is left out."""
import json
import os
from pathlib import Path
import shutil
import socket
import statistics
import subprocess
import sys
import tempfile
import time

root = Path(__file__).resolve().parents[1]
RUNS, COUNT, ROWS = 5, 5000, 100000
NAVE = """import "std/NAME.nave" as server
import "std/sqlite.nave" as sqlite
import "std/collections.nave" as items

unit Main
    url: Text
    work: Text
    uses network, clock
    out Text
    let database = try server.Open(url) else error
    var total = 0
    if work == "insert"
        do try server.Script(database, "TRUNCATE TABLE items") else error
        do try server.Begin(database) else error
        for n in items.RangeInt(0, COUNT)
            do try server.Run(database, "INSERT INTO items (id, name, price) VALUES (A, B, C)", [n, "item " + toText(n), 12.5]) else error
        end
        do try server.Finish(database, true) else error
    else if work == "find"
        for n in items.RangeInt(0, COUNT)
            let rows = try server.Query(database, "SELECT name FROM items WHERE id = A", [n]) else error
            set total = total + size(rows)
        end
    else if work == "read"
        let rows = try server.Query(database, "SELECT id, name, price FROM many", []) else error
        set total = size(rows)
    end
    => toText(total)
end
"""
WORK = {"insert": ["TRUNCATE TABLE items;", "BEGIN;", *(f"INSERT INTO items (id, name, price) VALUES ({n}, 'item {n}', 12.5);" for n in range(COUNT)), "COMMIT;"],
        "find": [f"SELECT name FROM items WHERE id = {n};" for n in range(COUNT)], "read": ["SELECT id, name, price FROM many;"], "nothing": []}
TABLES = "CREATE TABLE items (id INT PRIMARY KEY, name VARCHAR(50), price NUMERIC(10,2)); CREATE TABLE many (id INT PRIMARY KEY, name VARCHAR(50), price NUMERIC(10,2));"


def free():
    with socket.create_server(("127.0.0.1", 0)) as listener:
        return listener.getsockname()[1]


def postgres(folder):
    found = sorted(Path("/usr/lib/postgresql").glob("*/bin"))
    if not found:
        return None
    port, data = free(), folder / "postgres"
    (folder / "password").write_text("pw")
    subprocess.run([found[-1] / "initdb", "-D", data, "-U", "me", "-A", "scram-sha-256", "--pwfile", folder / "password", "-E", "UTF8", "--locale=C"], check=True, capture_output=True)
    process = subprocess.Popen([found[-1] / "postgres", "-D", data, "-p", str(port), "-k", ""], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    client = [found[-1] / "psql", "-qAtX", "-v", "ON_ERROR_STOP=1", f"postgres://me:pw@127.0.0.1:{port}/postgres"]
    fill = TABLES + f"INSERT INTO many SELECT i, 'item ' || i, 12.5 FROM generate_series(1, {ROWS}) AS i; ANALYZE;"
    return f"postgres://me:pw@127.0.0.1:{port}/postgres", client, fill, process.terminate, process


def mysql(folder):
    path = os.environ.get("PATH", "") + ":/usr/sbin"
    install, server, client, admin = (shutil.which(name, path=path) for name in ("mariadb-install-db", "mariadbd", "mariadb", "mariadb-admin"))
    if not (install and server and client and admin):
        return None
    port, data, start = free(), folder / "mysql", folder / "start.sql"
    start.write_text("CREATE DATABASE shop;\nCREATE USER me@'%' IDENTIFIED BY 'pw';\nGRANT ALL ON *.* TO me@'%';\n")
    subprocess.run([install, "--no-defaults", f"--datadir={data}", "--skip-test-db"], check=True, capture_output=True)
    process = subprocess.Popen([server, "--no-defaults", f"--datadir={data}", f"--port={port}", f"--socket={folder / 'socket'}", "--bind-address=127.0.0.1", "--skip-name-resolve", f"--init-file={start}"],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    login = ["--no-defaults", "-h127.0.0.1", f"-P{port}", "-ume", "-ppw", "--skip-ssl"]
    fill = TABLES + f"INSERT INTO many SELECT seq, concat('item ', seq), 12.5 FROM seq_1_to_{ROWS};"
    return f"mysql://me:pw@127.0.0.1:{port}/shop", [client, *login, "-BN", "shop"], fill, lambda: subprocess.run([admin, *login, "shutdown"], check=True, capture_output=True), process


def measure(name, folder, url, client, fill):
    for _ in range(100):
        if not subprocess.run(client, input="SELECT 1;", capture_output=True, text=True).returncode:
            break
        time.sleep(0.1)
    subprocess.run(client, input=fill, text=True, check=True, capture_output=True)
    marks = ("$1", "$2", "$3") if name == "postgres" else ("?", "?", "?")
    source = NAVE.replace("NAME", name).replace("COUNT", str(COUNT)).replace("(A, B, C)", f"({', '.join(marks)})").replace("id = A", f"id = {marks[0]}")
    (folder / f"{name}.nave").write_text(source)
    for backend in ("native", "c"):
        subprocess.run([root / "build/nave", "build", folder / f"{name}.nave", "--backend", backend, "-o", folder / f"{name}.{backend}"], check=True)
    times = {}
    for _ in range(RUNS):
        for work, lines in WORK.items():
            for kind in ("native", "c", "client"):
                command = client if kind == "client" else [folder / f"{name}.{kind}", url, work]
                start = time.perf_counter()
                done = subprocess.run(["/usr/bin/time", "-f", "%U %S %M", *command], input="\n".join(lines) if kind == "client" else "", capture_output=True, text=True, check=True)
                spent = (time.perf_counter() - start) * 1000
                expected = {"find": COUNT, "read": ROWS}.get(work, 0)
                assert kind == "client" or done.stdout.strip() == str(expected), done.stdout
                user, system, peak = done.stderr.split("\n")[-2].split()
                times.setdefault(work, {}).setdefault(kind, []).append((spent, (float(user) + float(system)) * 1000, int(peak)))
    return {"executable_bytes": (folder / f"{name}.native").stat().st_size,
            **{work: {kind: dict(zip(("median_ms", "own_cpu_ms", "peak_kb"), (round(statistics.median(column)) for column in zip(*runs)))) for kind, runs in kinds.items()} for work, kinds in times.items()}}


with tempfile.TemporaryDirectory() as directory:
    folder = Path(directory)
    (folder / "std").symlink_to(root / "std")
    results = {"runs": RUNS, "work": {"insert": f"{COUNT} inserts in one transaction", "find": f"{COUNT} lookups by id", "read": f"one query for {ROWS} rows", "nothing": "connect and log in"}}
    for name, start in (("postgres", postgres), ("mysql", mysql)):
        server = start(folder)
        if not server:
            print(f"{name}: no server installed", file=sys.stderr)
            continue
        url, client, fill, stop, process = server
        try:
            results[name] = measure(name, folder, url, client, fill)
        finally:
            stop()
            process.wait(30)
    print(json.dumps(results, indent=2))
