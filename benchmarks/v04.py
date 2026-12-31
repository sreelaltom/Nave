"""Measure module context size and local incremental build times."""
import argparse
import json
from pathlib import Path
import platform
import statistics
import subprocess
import tempfile
import time

ROOT = Path(__file__).resolve().parents[1]
NAVE = ROOT / "build/nave"


def invoke(*args):
    return subprocess.run([str(NAVE), *map(str, args)], capture_output=True,
                          text=True, encoding="utf-8", check=True)


def elapsed(call, repeats):
    samples = []
    for _ in range(repeats):
        start = time.perf_counter_ns()
        call()
        samples.append((time.perf_counter_ns() - start) / 1_000_000)
    return round(statistics.median(samples), 3)


def project(directory, count):
    imports = []
    for i in range(count):
        name = f"m{i:03}"
        imports.append(f'import "{name}.nave" as {name}')
        (directory / f"{name}.nave").write_text(
            f"export unit Value\n    out Int\n    => {i}\nend\n", encoding="utf-8")
    (directory / "main.nave").write_text(
        "\n".join(imports) + f"\n\nunit Main\n    out Int\n    => m{count-1:03}.Value()\nend\n",
        encoding="utf-8")


def token_counts(directory, encoding_names):
    import tiktoken
    full = "\n".join(f"# {p.name}\n{p.read_text(encoding='utf-8')}"
                     for p in sorted(directory.glob("*.nave")))
    main = directory / "main.nave"
    contract = invoke("context", main, "--unit", "Main").stdout
    compact = invoke("context", main, "--unit", "Main", "--deps", "--source", "--compact").stdout
    structured = invoke("context", main, "--unit", "Main", "--deps", "--source", "--json").stdout
    result = {}
    for name in encoding_names:
        enc = tiktoken.get_encoding(name)
        result[name] = {label: len(enc.encode(text)) for label, text in {
            "full_project": full, "contract": contract,
            "selected_source_compact": compact, "selected_source_json": structured
        }.items()}
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--modules", type=int, default=100)
    parser.add_argument("--repeats", type=int, default=5)
    parser.add_argument("--runtime", action="store_true", help="compare native and C runtime performance")
    parser.add_argument("--tokens", action="store_true", help="requires optional tiktoken")
    args = parser.parse_args()
    if args.modules < 1 or args.repeats < 1:
        parser.error("modules and repeats must be positive")
    with tempfile.TemporaryDirectory() as tmp:
        directory = Path(tmp)
        project(directory, args.modules)
        entry = directory / "main.nave"
        output = directory / "app"
        check_cold = elapsed(lambda: invoke("check", entry), args.repeats)
        invoke("check", entry, "--incremental")
        check_cached = elapsed(lambda: invoke("check", entry, "--incremental"), args.repeats)
        invoke("build", entry, "--backend", "native", "--incremental", "-o", output)
        build_cached = elapsed(lambda: invoke("build", entry, "--backend", "native",
                                               "--incremental", "-o", output), args.repeats)
        report = {
            "platform": platform.platform(),
            "machine": platform.machine(),
            "modules": args.modules,
            "repeats": args.repeats,
            "median_ms": {"check": check_cold, "check_cached": check_cached,
                          "build_cached": build_cached},
        }
        if args.runtime:
            fib = directory / "fib.nave"
            fib.write_text("unit Fib\n    n: Int\n    out Int\n    if n < 2\n        => n\n"
                           "    else\n        => Fib(n - 1) + Fib(n - 2)\n    end\nend\n"
                           "unit Main\n    out Int\n    => Fib(32)\nend\n", encoding="utf-8")
            timings = {}
            outputs = []
            for backend in ("native", "c"):
                executable = directory / ("fib-" + backend)
                build_ms = elapsed(lambda: invoke("build", fib, "--backend", backend,
                                                   "-o", executable), args.repeats)
                def execute():
                    return subprocess.run([str(executable)], capture_output=True, text=True,
                                          check=True).stdout
                outputs.append(execute())
                timings[backend] = {"build_ms": build_ms,
                                    "run_ms": elapsed(execute, args.repeats)}
            if outputs[0] != outputs[1]:
                raise RuntimeError("Backend outputs differ")
            report["fib_32"] = timings
        if args.tokens:
            report["tokens"] = token_counts(directory, ("o200k_base", "cl100k_base"))
        print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
