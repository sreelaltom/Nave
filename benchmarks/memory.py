"""Compare time and peak memory of two compilers, such as before and after a change.

python3 benchmarks/memory.py OLD_REPOSITORY prints both, each with its own libraries.
"""
import json
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile
import time

root = Path(__file__).resolve().parents[1]
RUNS = 9
IMPORTS = "".join(f'import "std/{m}.nave" as {a}\n' for m, a in
                  (("collections", "items"), ("exact", "exact"), ("fs", "fs"), ("io", "io"), ("json", "json"), ("text", "text")))
workloads = {
    "hello": "unit Main\n    path: Text\n    out Text\n    => path\nend",
    "json_round_trip": """unit Main
    path: Text
    uses files
    out Int
    let file = fs.Read(path)
    let parsed = json.Parse(file.value)
    => size(json.Write(parsed.value, 0))
end""",
    "short_records": """record Entry
    name: Text
    tags: List[Text]
end
unit Main
    path: Text
    out Text
    var entry = Entry(path, List[Text]())
    for left in items.RangeInt(0, 500000)
        set entry = Entry("entry " + toText(left), ["a", entry.name])
    end
    => entry.name
end""",
    "kept_records": """record Entry
    name: Text
    number: Int
end
unit Main
    path: Text
    out Int
    var entries = List[Entry]()
    for n in items.RangeInt(0, 200000)
        set entries = append(entries, Entry("entry " + toText(n), n))
    end
    => entries[199999].number
end""",
    "grow_text": """unit Main
    path: Text
    out Int
    var long = ""
    for n in items.RangeInt(0, 20000)
        set long = long + "ab"
    end
    => size(long)
end""",
    "sort_and_distinct": """unit Main
    path: Text
    out Int
    var values = List[Int]()
    for n in items.RangeInt(0, 50000)
        set values = append(values, n * 7919 % 100003)
    end
    => items.SortInt(values)[100] + size(items.DistinctInt(items.SliceInt(values, 0, 1000)))
end""",
    "recursion": """unit Fib
    n: Int
    out Int
    if n < 2
        => n
    end
    => Fib(n - 1) + Fib(n - 2)
end
unit Main
    path: Text
    out Text
    => toText(Fib(30))
end""",
}
trees = {"before": Path(sys.argv[1]).resolve(), "after": root} if len(sys.argv) > 1 else {"now": root}
results = {"runs": RUNS, "includes": "process startup"}
with tempfile.TemporaryDirectory() as directory:
    data = Path(directory) / "data.json"
    data.write_text(json.dumps([{"id": i, "name": f"user {i}", "tags": ["a", "b"], "on": True} for i in range(5000)]))
    commands = {}
    for tree, path in trees.items():
        place = Path(directory) / tree
        place.mkdir()
        (place / "std").symlink_to(path / "std")
        for name, source in workloads.items():
            (place / f"{name}.nave").write_text(IMPORTS + source + "\n")
            for backend in ("native", "c"):
                app = place / f"{name}-{backend}"
                subprocess.run([path / "build/nave", "build", place / f"{name}.nave", "--backend", backend, "-o", app], check=True)
                commands[name, backend, tree] = [str(app), str(data)]
    samples = {key: [] for key in commands}
    for _ in range(RUNS):
        for key, command in commands.items():
            start = time.perf_counter()
            subprocess.run(command, stdout=subprocess.DEVNULL, check=True)
            samples[key].append(time.perf_counter() - start)
    for (name, backend, tree), command in commands.items():
        # A child of this script would inherit the script's own peak, so use time(1).
        timed = subprocess.run(["/usr/bin/time", "-f", "%M", *command], capture_output=True, text=True, check=True)
        results.setdefault(name, {}).setdefault(backend, {})[tree] = {
            "median_ms": round(1000 * statistics.median(samples[name, backend, tree]), 1),
            "peak_kb": int(timed.stderr.split()[-1]), "file_bytes": Path(command[0]).stat().st_size}
print(json.dumps(results, indent=2))
