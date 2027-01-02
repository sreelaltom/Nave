"""Measure edit context size and check that it is enough to compile each unit.

For every unit reachable from the examples, rebuild a program from the edit
context alone: the unit's source, its record types and a stub for each contract.
"""
import json
from pathlib import Path
import re
import statistics
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
nave = root / "build/nave"
entries = ["examples/backend/main.nave", "examples/std/expenses.nave", "examples/interop/zlib.nave", "examples/std/report.nave", "examples/std/core.nave", "examples/modules/main.nave",
           "examples/collections.nave", "examples/order.nave", "examples/fibonacci.nave"]


def context(entry, *options):
    return subprocess.check_output([str(nave), "context", str(root / entry), *options], text=True)


def flatten(text, aliases):
    """Turn alias.Name and path::Name into plain names outside text literals."""
    parts = re.split(r'("(?:\\.|[^"\\])*")', text)
    for i in range(0, len(parts), 2):
        for alias in aliases:
            parts[i] = re.sub(rf"(?<![\w.]){alias}\.(?=\w)", alias + "_", parts[i])
        parts[i] = re.sub(r"[\w./-]+::(\w+)", r"outside_\1", parts[i])
    return "".join(parts)


def conversions(types):
    """Stubs for the units behind [5, name] and Item(row), which the language guide explains instead of each context."""
    lines = []
    for kind in ("Int", "Decimal", "Bool", "Text"):
        lines += [f"export unit Of{kind}", f"    value: {kind}", "    out sqlite.Value", f"    => Of{kind}(value)", "end"]
        if "sqlite.Row" not in types:
            continue
        lines += [f"record Found{kind}", "    ok: Bool", f"    value: {kind}", "    error: Text", "end",
                  f"export unit {kind}Of", "    row: sqlite.Row", "    column: Text", f"    out Found{kind}",
                  f"    => {kind}Of(row, column)", "end"]
    return lines


def standalone(edit):
    lines = [re.sub(r"^export ", "", edit["source"])]
    for record in edit["types"]:
        lines += [f"record {record['record']}"]
        lines += [f"    {name}: {type_}" for name, type_ in record["fields"].items()] + ["end"]
    for unit in edit["uses"]:
        # A stub that calls itself type-checks for any output type.
        lines += [f"unit {unit['unit']}"]
        lines += [f"    {name}: {type_}" for name, type_ in unit["inputs"].items()]
        if unit.get("capabilities"):
            lines += [f"    uses {', '.join(unit['capabilities'])}"]
        lines += [f"    out {unit['output']}", f"    => {unit['unit']}({', '.join(unit['inputs'])})", "end"]
    types = [record["record"] for record in edit["types"]]
    if "sqlite.Value" in types:
        lines += conversions(types)
    return flatten("\n".join(lines) + "\n", edit["imports"])


rows, seen = [], set()
with tempfile.TemporaryDirectory() as directory:
    program = Path(directory) / "unit.nave"
    for entry in entries:
        units = [item["unit"] for item in json.loads(context(entry, "--json"))]
        base = (root / entry).parent
        for unit in units:
            path = (base / unit.split("::")[0]).resolve() if "::" in unit else root / entry
            if (path, unit.split("::")[-1]) in seen:
                continue
            seen.add((path, unit.split("::")[-1]))
            program.write_text(standalone(json.loads(context(entry, "--unit", unit, "--edit", "--json"))))
            check = subprocess.run([str(nave), "check", str(program)], capture_output=True, text=True)
            if check.returncode:
                raise SystemExit(f"Edit context for {unit} is not sufficient: {check.stderr}\n{program.read_text()}")
            edit = len(context(entry, "--unit", unit, "--edit").encode())
            rows.append((unit, edit, len(path.read_bytes())))
    row = len(context("examples/std/report.nave", "--unit", "Row", "--edit").encode())
    row_source = len(context("examples/std/report.nave", "--unit", "Row", "--deps", "--source", "--compact").encode())
largest = max(rows, key=lambda item: item[1])
print(json.dumps({
    "units_checked": len(rows),
    "sufficient_to_type_check": len(rows),
    "utf8_bytes": {
        "edit_context_median": statistics.median(item[1] for item in rows),
        "edit_context_largest": {"unit": largest[0].split("::")[-1], "bytes": largest[1]},
        "containing_file_median": statistics.median(item[2] for item in rows),
        "report_Row": {"edit_context": row, "source_with_dependencies": row_source}}}, indent=2))
