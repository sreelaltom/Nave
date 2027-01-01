"""Time JSON, exact numbers and line reading against equivalent Python programs."""
import json
from pathlib import Path
import statistics
import subprocess
import sys
import tempfile
import time

root = Path(__file__).resolve().parents[1]
nave = root / "build/nave"
RUNS = 9
workloads = {
    "json_round_trip": ("""import "std/fs.nave" as fs
import "std/json.nave" as json
unit Main
    path: Text
    uses files
    out Int
    let file = fs.Read(path)
    let parsed = json.Parse(file.value)
    => size(json.Write(parsed.value, 0))
end
""", "import json,sys\nprint(len(json.dumps(json.load(open(sys.argv[1])),separators=(',',':'),ensure_ascii=False)))", "data.json"),
    "exact_sum": ("""import "std/exact.nave" as exact
import "std/collections.nave" as items
unit Main
    path: Text
    out Text
    var total = exact.Of(0, 2)
    for n in items.RangeInt(0, 200000)
        set total = exact.Add(total, exact.Round(exact.Multiply(exact.Of(n, 2), exact.Of(1075, 3)), 2))
    end
    => exact.Show(total)
end
""", "from decimal import Decimal as D,ROUND_HALF_EVEN\nt=D(0)\nfor n in range(200000): t+=(D(n).scaleb(-2)*D('1.075')).quantize(D('0.01'),ROUND_HALF_EVEN)\nprint(t)", "data.json"),
    "read_lines": ("""import "std/io.nave" as io
unit Next
    file: io.Stream
    total: Int
    uses files
    out Int
    let line = io.NextLine(file)
    if not line.ok
        => total
    end
    => Next(file, total + size(line.value))
end
unit Main
    path: Text
    uses files
    out Int
    let file = io.OpenRead(path)
    => Next(file.value, 0)
end
""", "import sys\nprint(sum(len(l.rstrip('\\n')) for l in open(sys.argv[1])))", "lines.txt"),
}


def measure(command):
    start = time.perf_counter()
    output = subprocess.run(command, stdout=subprocess.PIPE, text=True, check=True).stdout
    return time.perf_counter() - start, output


def peak(command):
    # A child of this script would inherit the script's own peak, so use time(1).
    run = subprocess.run(["/usr/bin/time", "-f", "%M", *command], capture_output=True, text=True, check=True)
    return int(run.stderr.split()[-1])


results = {"runs": RUNS, "includes": "process startup"}
with tempfile.TemporaryDirectory() as directory:
    place = Path(directory)
    (place / "std").symlink_to(root / "std")
    (place / "data.json").write_text(json.dumps([{"id": i, "name": f"user {i}", "tags": ["a", "b"], "on": True} for i in range(5000)]))
    (place / "lines.txt").write_text("some words on a line\n" * 200000)
    for name, (source, python, data) in workloads.items():
        (place / "main.nave").write_text(source)
        (place / "main.py").write_text(python)
        commands = {"python": [sys.executable, str(place / "main.py")]}
        for backend in ("native", "c"):
            subprocess.run([nave, "build", place / "main.nave", "--backend", backend, "-o", place / backend], check=True)
            commands[backend] = [str(place / backend)]
        samples = {key: [] for key in commands}
        for _ in range(RUNS):
            outputs = set()
            for key, command in commands.items():
                seconds, output = measure([*command, str(place / data)])
                samples[key].append(seconds)
                outputs.add(output)
            if len(outputs) != 1:
                raise SystemExit(f"{name}: outputs differ {outputs}")
        results[name] = {key: {"median_ms": round(1000 * statistics.median(values), 1),
                               "peak_kb": peak([*commands[key], str(place / data)])} for key, values in samples.items()}
print(json.dumps(results, indent=2))
