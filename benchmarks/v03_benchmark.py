"""Measure v0.3 context tokens or evaluate candidate edits with the standalone compiler."""
import argparse
import json
from pathlib import Path
import subprocess

ROOT = Path(__file__).resolve().parents[1]
NAVE = ROOT / "build/nave"
TASKS = ROOT / "benchmarks/v03"


def run(*args):
    command = [str(NAVE), *map(str, args)]
    try:
        return subprocess.run(command, capture_output=True, text=True, encoding="utf-8", timeout=30)
    except subprocess.TimeoutExpired:
        return subprocess.CompletedProcess(command, 124, "", "Timed out")


def measure():
    try:
        import tiktoken
    except ImportError:
        raise SystemExit("Install tiktoken with pip install -e '.[bench]'")
    source = (ROOT / "examples/collections.nave").read_text(encoding="utf-8")
    context = {}
    for label, flags in {
        "contract_text": [],
        "contract_json": ["--json"],
        "source_bundle_json": ["--deps", "--source", "--json"],
    }.items():
        result = run("context", ROOT / "examples/collections.nave", "--unit", "Main", *flags)
        result.check_returncode()
        context[label] = result.stdout
    texts = {"full_source": source, **context}
    return {
        name: {label: len(tiktoken.get_encoding(name).encode(text)) for label, text in texts.items()}
        for name in ("o200k_base", "cl100k_base")
    }


def evaluate(directory):
    tasks = json.loads((TASKS / "tasks.json").read_text(encoding="utf-8"))
    results = []
    for task in tasks:
        candidate = directory / (task["id"] + ".nave")
        passed = candidate.exists() and run("check", candidate).returncode == 0
        if passed:
            for case in task["cases"]:
                result = run("run", candidate, "--entry", case["entry"], *case["args"])
                if result.returncode or result.stdout.rstrip("\n") != case["output"]:
                    passed = False
                    break
        results.append({"task": task["id"], "passed": passed})
    return {"passed": sum(r["passed"] for r in results), "total": len(results), "tasks": results}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)
    sub.add_parser("measure")
    ev = sub.add_parser("evaluate")
    ev.add_argument("directory", type=Path)
    args = parser.parse_args()
    report = measure() if args.command == "measure" else evaluate(args.directory)
    print(json.dumps(report, indent=2))


if __name__ == "__main__":
    main()
