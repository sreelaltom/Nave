"""Check that links in the documents lead somewhere, and that options, variables, libraries, examples and sources are documented."""
from pathlib import Path
import re
import sys

root = Path(__file__).resolve().parents[1]
problems = []


def prose(path):
    """A document without code, in which brackets and # mean something else."""
    return re.sub(r"`[^`\n]*`", "x", re.sub(r"^```.*?^```$", "", path.read_text(), flags=re.S | re.M))


def anchors(path):
    text = re.sub(r"^```.*?^```$", "", path.read_text(), flags=re.S | re.M)
    return {re.sub(r"[^\w\- ]", "", title.lower()).strip().replace(" ", "-") for title in re.findall(r"^#+ (.+)$", text, re.M)}


pages = [root / "README.md", root / "AGENTS.md", root / "CONTRIBUTING.md", *(root / "docs").glob("*.md"), *(root / "examples").rglob("*.md"), root / "benchmarks/README.md"]
links = 0
for page in pages:
    for link in re.findall(r"\]\(([^)\s]+)\)", prose(page)):
        if link.startswith("http"):
            continue
        links += 1
        name, _, anchor = link.partition("#")
        target = page.parent / name if name else page
        if not target.exists():
            problems.append(f"{page.relative_to(root)}: {link} does not exist")
        elif anchor and anchor not in anchors(target):
            problems.append(f"{page.relative_to(root)}: {link} has no such heading")


def need(words, page, what):
    text = (root / page).read_text()
    for word in sorted(words):
        if not re.search(r"(?<![\w-])" + re.escape(word) + r"(?![\w-])", text):
            problems.append(f"{page} does not mention the {what} {word}")
    return len(words)


main = (root / "src/main.cpp").read_text()
sources = main + "".join(path.read_text() for path in (root / "src").glob("*.hpp"))
count = need(set(re.findall(r'a == "(--?[a-z-]+)"', main)) | {"--version", "--help"}, "docs/compiler.md", "option")
count += need({name for name in re.findall(r'(?:getenv|N_C\(getenv\))\("([A-Z_]+)"\)', sources) if name != "PATH"}, "docs/compiler.md", "variable")
count += need({path.name for path in (root / "src").iterdir()}, "docs/compiler.md", "source file")
# Programs do not use wire.nave, which postgres.nave and mysql.nave share.
libraries = {path.stem for path in (root / "std").glob("*.nave")} - {"wire"}
count += need(libraries, "docs/ai-guide.md", "library")
names = {"sqlite": "SQLite", "mysql": "MySQL", **{name: name.upper() for name in ("io", "fs", "url", "http", "json")}}
count += need({names.get(name, name.capitalize()) for name in libraries}, "docs/standard-library.md", "library")
count += need({str(path.relative_to(root / "examples")).split("/")[0] if path.parent.name in ("modules", "backend", "accounts") else path.name
               for path in (root / "examples").rglob("*.nave")}, "docs/README.md", "example")
count += need({path.name for path in (root / "docs").glob("*.md") if path.name != "README.md"}, "docs/README.md", "document")
print("\n".join(problems) or f"{links} links and {count} documented names are right")
sys.exit(bool(problems))
