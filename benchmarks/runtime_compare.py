"""Compare recursive Fibonacci using Nave native, Python, C and C++."""
import json
from pathlib import Path
import platform
import shutil
import statistics
import subprocess
import sys
import tempfile
import time

root = Path(__file__).resolve().parents[1]
nave = root / "build/nave"
n = 30
expected = "832040"


def measure(command):
    start = time.perf_counter_ns()
    output = subprocess.check_output(list(map(str, command)), text=True).strip()
    elapsed = (time.perf_counter_ns() - start) / 1e6
    if output != expected:
        raise ValueError(f"Unexpected output: {output}")
    return elapsed


with tempfile.TemporaryDirectory() as directory:
    folder = Path(directory)
    fib = folder / "fib.nave"
    fib.write_text(f"unit Fib\n    n: Int\n    out Int\n    if n < 2\n"
                   f"        => n\n    else\n        => Fib(n - 1) + Fib(n - 2)\n"
                   f"    end\nend\nunit Main\n    out Int\n    => Fib({n})\nend\n")
    py = folder / "fib.py"
    py.write_text("import sys\ndef fib(n):\n    if n < 2: return n\n"
                  "    return fib(n-1) + fib(n-2)\nprint(fib(int(sys.argv[1])))\n")
    body = ("#include <stdio.h>\n#include <stdlib.h>\n"
            "long long fib(int n) { if (n < 2) return n; return fib(n-1)+fib(n-2); }\n"
            'int main(int argc, char **argv) { if (argc != 2) return 1; '
            'printf("%lld\\n", fib(atoi(argv[1]))); return 0; }\n')
    commands = {"python": [sys.executable, py, str(n)]}
    builds = {}
    for name, compiler in (("nave", None), ("c", "cc"), ("cpp", "c++")):
        app = folder / name
        if compiler:
            executable = shutil.which(compiler)
            if not executable:
                raise SystemExit(f"Missing compiler {compiler}")
            source = folder / ("fib.c" if name == "c" else "fib.cpp")
            source.write_text(body)
            build = [executable, "-O2", str(source), "-o", str(app)]
        else:
            build = [str(nave), "build", str(fib), "--backend", "native", "-o", str(app)]
        start = time.perf_counter_ns()
        subprocess.run(build, check=True, stdout=subprocess.DEVNULL)
        builds[name] = round((time.perf_counter_ns() - start) / 1e6, 3)
        commands[name] = [app] if name == "nave" else [app, str(n)]
    results = {name: round(statistics.median(measure(cmd) for _ in range(3)), 3)
               for name, cmd in commands.items()}
    print(json.dumps({"platform": platform.platform(), "workload": "recursive fib(30)",
                      "repeats": 3, "runtime_ms_median": results,
                      "build_ms_single_run": builds}, indent=2))
