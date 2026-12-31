"""Count real model tokens for equivalent source layouts and context bundles."""
import argparse
from contextlib import redirect_stdout
import io
import json
from pathlib import Path
import re
import tempfile

from nave.cli import main as cli
from nave.compiler import Compiler, parse

ROOT = Path(__file__).resolve().parents[1]


def compact_source(source):
    """Remove comments, indentation and optional operator whitespace."""
    lines = []
    for line in source.splitlines():
        line = line.split("#", 1)[0].strip()
        if line:
            line = re.sub(r"\s*([:+*<>=(),-])\s*", r"\1", line)
            lines.append(line)
    return "\n".join(lines) + "\n"


def synthetic_project(count=100):
    parts = ["unit Multiply\n    a: Int\n    b: Int\n    out Int\n    => a * b\nend"]
    for i in range(count):
        parts.append(f"unit Item{i:03}\n    value: Int\n    out Int\n    => Multiply(value, {i + 1})\nend")
    parts.append("unit Main\n    out Int\n    => Item042(2)\nend")
    return "\n\n".join(parts) + "\n"


def checked(source):
    compiler = Compiler(parse(source))
    compiler.compile()
    return compiler


def context_text(path, unit, *flags):
    output = io.StringIO()
    with redirect_stdout(output):
        status = cli(["context", str(path), "--unit", unit, *flags])
    if status:
        raise RuntimeError("context command failed")
    return output.getvalue()


def measurements(source, unit, encodings):
    compiler = checked(source)
    compact = compact_source(source)
    other = checked(compact)
    if compiler.compile() != other.compile():
        raise ValueError("layout changed generated C")
    lines = source.splitlines()
    closure = compiler.context(unit, dependencies=True)
    selected = "\n\n".join(
        "\n".join(lines[compiler.units[item["unit"]].line - 1:
                         compiler.units[item["unit"]].end_line])
        for item in closure
    ) + "\n"
    with tempfile.TemporaryDirectory() as tmp:
        path = Path(tmp) / "project.nave"
        path.write_text(source, encoding="utf-8")
        texts = {
            "full_source": source,
            "compact_full_source": compact,
            "dependency_source": selected,
            "contract_text": context_text(path, unit, "--deps"),
            "contract_json": context_text(path, unit, "--deps", "--json"),
            "source_and_contract_json": context_text(path, unit, "--deps", "--source", "--json"),
        }
    result = {}
    for name, encoding in encodings.items():
        counts = {label: len(encoding.encode(text)) for label, text in texts.items()}
        full = counts["full_source"]
        result[name] = {
            "tokens": counts,
            "dependency_source_reduction_percent": round(100 * (1 - counts["dependency_source"] / full), 2),
            "compact_source_reduction_percent": round(100 * (1 - counts["compact_full_source"] / full), 2),
        }
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path)
    args = parser.parse_args()
    try:
        import tiktoken
    except ImportError:
        parser.exit(1, "Install the optional benchmark dependency with pip install -e '.[bench]'\n")
    encodings = {name: tiktoken.get_encoding(name) for name in ("o200k_base", "cl100k_base")}
    report = {
        "tokenizer": "tiktoken",
        "tokenizer_version": tiktoken.__version__,
        "cases": {
            "order": measurements((ROOT / "examples/order.nave").read_text(encoding="utf-8"), "OrderTotal", encodings),
            "synthetic_100_units": measurements(synthetic_project(), "Main", encodings),
        },
    }
    output = json.dumps(report, indent=2) + "\n"
    if args.output:
        args.output.write_text(output, encoding="utf-8")
    else:
        print(output, end="")


if __name__ == "__main__":
    main()
