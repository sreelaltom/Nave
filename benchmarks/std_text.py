"""Measure selected text-library context and small local join workloads."""
import json
from pathlib import Path
import platform
import shutil
import statistics
import subprocess
import tempfile
import time

root = Path(__file__).resolve().parents[1]
nave = root / "build/nave"


def call(*args):
    return subprocess.check_output([str(nave), *map(str, args)], text=True)


def median_ms(command):
    samples = []
    for _ in range(5):
        start = time.perf_counter_ns()
        subprocess.run(command, check=True, stdout=subprocess.DEVNULL)
        samples.append((time.perf_counter_ns() - start) / 1e6)
    return round(statistics.median(samples), 3)


with tempfile.TemporaryDirectory() as directory:
    folder = Path(directory)
    shutil.copy(root / "std/text.nave", folder / "text.nave")
    main = folder / "main.nave"
    main.write_text('import "text.nave" as text\nunit Main\n    out Int\n'
                    '    => size(text.Join(["a", "b"], ","))\nend\n')
    full = main.read_text() + (folder / "text.nave").read_text()
    selected = call("context", main, "--unit", "Main", "--deps", "--source", "--compact")
    result = {"platform": platform.platform(), "context_utf8_bytes": {
        "full": len(full.encode()), "selected": len(selected.encode())}, "join": {}}
    try:
        import tiktoken
    except ImportError:
        result["tokens"] = "unavailable: install tiktoken"
    else:
        enc = tiktoken.get_encoding("o200k_base")
        result["o200k_base"] = {"full": len(enc.encode(full)), "selected": len(enc.encode(selected))}
    for count in (100, 1000):
        main.write_text('import "text.nave" as text\nunit Main\n    out Int\n'
                        '    => size(text.Join([' + ",".join(['"x"'] * count) +
                        '], ","))\nend\n')
        result["join"][str(count)] = {}
        for backend in ("native", "c"):
            app = folder / ("app-" + backend)
            call("build", main, "--backend", backend, "-o", app)
            assert subprocess.check_output([str(app)], text=True).strip() == str(count * 2 - 1)
            result["join"][str(count)][backend] = {"run_ms": median_ms([str(app)])}
    print(json.dumps(result, indent=2))
