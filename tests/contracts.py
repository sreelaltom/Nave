"""Compare the contracts in the AI guides with the exported units and records in std/."""
from pathlib import Path
import re
import sys

root = Path(__file__).resolve().parents[1]
CONTRACT = re.compile(r"(record )?[A-Z]\w*\([^()]*\)( uses [a-z, ]+)?( out \S+)?$")


def exported():
    """Contracts by library, as in the guides. A result of the usual form needs no line of its own."""
    found = {}
    for path in sorted((root / "std").glob("*.nave")):
        if path.name == "wire.nave":  # Only for postgres.nave and mysql.nave, so models need not read it.
            continue
        for kind, name, body in re.findall(r"^export (unit|record) (\w+)\n(.*?)^end", path.read_text(), re.S | re.M):
            lines = [line.strip() for line in body.split("\n") if re.match(r" {4}[a-z]", line)]
            if kind == "unit":
                lines = lines[:next(i for i, line in enumerate(lines) if line.startswith("out ")) + 1]
            fields = ", ".join(line for line in lines if re.match(r"\w+: ", line))
            rest = "".join(" " + line for line in lines if line.startswith(("uses ", "out ")) and line != "uses nothing")
            contract = f"{name}({fields}){rest}"
            if kind == "record":
                if contract == f"{name}(ok: Bool, value: {name[6:]}, error: Text)":
                    continue
                contract = "record " + contract
            found.setdefault(path.name, set()).add(contract)
    return found


def documented():
    found, library, wrong = {}, None, []
    for page in ("ai-guide.md", "ai-libraries.md"):
        text = (root / "docs" / page).read_text()
        # Contracts are in the blocks without a language.
        for language, block in re.findall(r"^```(\w*)\n(.*?)^```$", text, re.S | re.M):
            for line in [] if language else block.split("\n"):
                title = re.match(r"# (\w+\.nave)", line)
                if title:
                    library = title[1]
                    continue
                shared = re.match(r"# (\([^()]*\) out \w+)[^:]*: (.+)", line)
                if shared and library:
                    lines = [name + shared[1] for name in shared[2].split()]
                else:
                    lines = [line.split("  # ")[0].strip()]
                for contract in lines:
                    if not re.match(r"(record )?[A-Z]\w*\(", contract):
                        continue
                    if not CONTRACT.match(contract):
                        wrong.append(f"{page}: {contract} is not a contract")
                    types = ("Int", "Text") if re.search(r"\wT\b", contract) else ("",)
                    for name in types:
                        full = re.sub(r"T\b", name, contract) if name else contract
                        if not re.match(r"record Result(\w+)\(ok: Bool, value: \1, error: Text\)$", full):
                            if full in found.setdefault(library, set()):
                                wrong.append(f"{page}: {library} lists {full} twice")
                            found[library].add(full)
    return found, wrong


source, (pages, problems) = exported(), documented()
for library in sorted(set(source) | set(pages), key=str):
    for contract in sorted(source.get(library, set()) - pages.get(library, set())):
        problems.append(f"{library}: the guides miss {contract}")
    for contract in sorted(pages.get(library, set()) - source.get(library, set())):
        problems.append(f"{library}: the guides list {contract}, which does not exist")
print("\n".join(problems) or f"{sum(map(len, source.values()))} contracts in the AI guides match the source")
sys.exit(bool(problems))
