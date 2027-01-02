"""Compare the parser written in Nave with the one in the C++ compiler.

Both print how they read a program and its mistakes, with compiler/syntax.nave and nave syntax. The programs are
those in the repository, and copies of them with random damage. tests/nave_checker.py does the same for mistakes in
names and types, and uses compare() from here. NAVE_PARSER_DAMAGED sets how many of those, and
NAVE_PARSER_FIRST the first random seed.
"""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import random
import re
import resource
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
NAVE = ROOT / "build/nave"
SNIPPETS = ["(", ")", "[", "]", ":", ",", ".", "=", "==", "=>", "+", "-", "not ", " and ", " or ", '"', "#", " in ", "end", "else", "if x", "let ", "set ", "try ", " else ", "fail ",
            "unit A", "record B", "export ", "import ", "for i in xs", "while ", "uses ", "out ", "from ", "test \"a\"", "List[", "Map[Text, Int]", "1.5e", "7", "\\", "'", "return ", "x += 1", "{", "}"]


def read(output):
    """Splits the output into the tree, the problems by line and the mistakes by line."""
    tree, found = [], {"problem": {}, "mistake": {}}
    for line in output.splitlines():
        match = re.match(r"(problem|mistake) (\d+): (.*)", line)
        if match:
            found[match[1]][int(match[2])] = match[3]
        else:
            tree.append(line)
    return tree, found["problem"], found["mistake"]


def limits():
    """A parser that does not stop must not fill the memory."""
    resource.setrlimit(resource.RLIMIT_AS, (2 << 30, 2 << 30))
    resource.setrlimit(resource.RLIMIT_CPU, (20, 20))


def run(command):
    done = subprocess.run(command, capture_output=True, preexec_fn=limits)
    if done.returncode:
        raise RuntimeError(f"{command} ended with {done.returncode}: {done.stderr.decode(errors='replace')[:400]}")
    return done.stdout.decode(errors="replace")


def compare(parser, path):
    """Gives the differences, and how many statements both or only the Nave parser read."""
    old, new = run([NAVE, "syntax", path]), run([parser, path, ROOT / "std"])
    if old == new:
        return [], new.count(" = "), 0
    (tree, *found), (tree2, *found2) = read(old), read(new)
    if not any(line.startswith(("unit ", "test ")) for line in tree) and not any(found):
        # nave syntax leaves this message out, and it has no first line for an empty file.
        done = subprocess.run([NAVE, "check", path], capture_output=True, text=True)
        found[1][1] = re.sub(r"^.*?1: ", "", done.stderr.strip())
        tree = [line.replace("file 0 ", "file 1 ") for line in tree]
    wrong = [f"{word} {line}: C++ {one.get(line)!r}, Nave {two.get(line)!r}" for word, one, two in zip(("problem", "mistake"), found, found2)
             for line in sorted({*one, *two}) if one.get(line) != two.get(line)]
    both = alone = 0
    if len(tree) != len(tree2):
        first = next((i for i, pair in enumerate(zip(tree, tree2)) if pair[0].split(" = ")[0] != pair[1].split(" = ")[0]), min(len(tree), len(tree2)))
        wrong.append(f"tree: C++ {tree[first:first + 2]}, Nave {tree2[first:first + 2]}")
    else:
        for a, b in zip(tree, tree2):
            if a == b:
                both += " = " in a
            elif a.endswith(" = ?") and a[:-1] == b[:len(a) - 1]:
                alone += 1
            elif a.endswith(" = ?") and b.endswith(" = ?") and " __nave_m" in a:
                pass  # The name of a value that cannot have one.
            else:
                wrong.append(f"tree: C++ {a!r}, Nave {b!r}")
    return wrong, both, alone


def damaged(source, seed):
    """One to three random changes."""
    chance = random.Random(seed)
    lines = source.split("\n")
    for _ in range(chance.randint(1, 3)):
        at = chance.randrange(len(lines))
        line = lines[at]
        place = chance.randint(0, len(line))
        kind = chance.randrange(7)
        if kind == 0:
            del lines[at]
        elif kind == 1:
            lines.insert(at, lines[chance.randrange(len(lines))])
        elif kind == 2:
            lines[at] = line[:place] + chance.choice(SNIPPETS) + line[place:]
        elif kind == 3:
            lines[at] = line[:place] + line[place + chance.randint(1, 4):]
        elif kind == 4:
            lines.insert(at, " " * chance.randint(0, 8) + chance.choice(SNIPPETS) + chance.choice(["", "x", " y"]))
        elif kind == 5:
            words = line.split(" ")
            chance.shuffle(words)
            lines[at] = " ".join(words)
        else:
            lines[at] = line.replace(*chance.choice([("(", ""), (")", ""), ("=", ""), (" ", ""), (",", ""), ('"', ""), ("let", "var"), (":", ""), ("end", "}")]), 1)
        lines = lines or [""]
    return "\n".join(lines)


def operations():
    """The names that differ between the table of runtime operations in C++ and the one in Nave."""
    table = (ROOT / "src/operations.hpp").read_text().split("> operations = {\n")[1].split("\n};")[0]
    first = {}
    for row in table.splitlines():
        name, inputs, output, capability = re.fullmatch(r'\s*\{"(\w+)",\{(.*?)\},"([^"]+)","(\w+)"\},?', row).groups()
        first[name] = f'{name}({", ".join(re.findall(chr(34) + "(.*?)" + chr(34), inputs))}) {output} {capability}'
    second = {}
    for text in re.findall(r'set table = table \+ "(.*)"', (ROOT / "compiler/operations.nave").read_text()):
        for row in text.split("\\n")[:-1]:
            second[row.split("(")[0]] = row
    return len(first), sorted(name for name in first.keys() | second.keys() if first.get(name) != second.get(name))


def main():
    programs = sorted({path for folder in ("examples", "std", "benchmarks", "compiler", "docs") for path in (ROOT / folder).rglob("*.nave")})
    count, first = int(os.environ.get("NAVE_PARSER_DAMAGED", "600")), int(os.environ.get("NAVE_PARSER_FIRST", "1"))
    with tempfile.TemporaryDirectory() as folder, ThreadPoolExecutor(min(8, os.cpu_count() or 1)) as pool:
        parser = Path(folder) / "parser"
        run([NAVE, "build", ROOT / "compiler/syntax.nave", "-o", parser, "--allow", "files"])
        small = [path for path in programs if path.stat().st_size < 20000]

        def broken(seed):
            # Beside the original, so that imports lead to the same files.
            path = small[seed % len(small)]
            copy = Path(folder) / f"d{seed}" / path.relative_to(ROOT)
            copy.parent.mkdir(parents=True)
            for other in path.parent.glob("*.nave"):
                copy.with_name(other.name).write_bytes(other.read_bytes())
            copy.write_text(damaged(path.read_text(), seed))
            try:
                result = compare(parser, copy)
            except RuntimeError as error:
                result = [str(error)], 0, 0
            return result if not result[0] else (result[0] + [copy.read_text()] if "-v" in sys.argv else result[0], *result[1:])

        whole = list(pool.map(lambda path: compare(parser, path), programs))
        hurt = list(pool.map(broken, range(first, first + count)))
    known, strange = operations()
    failed = [("runtime operation " + name, ["differs between src/operations.hpp and compiler/operations.nave"]) for name in strange]
    failed += [(path, result[0]) for path, result in zip(programs, whole) if result[0]]
    failed += [(f"{small[seed % len(small)]} damaged by {seed}", result[0]) for seed, result in zip(range(first, first + count), hurt) if result[0]]
    for path, wrong in failed[:int(os.environ.get("SHOW", "12"))]:
        print(path, *wrong[:3], sep="\n    ")
    both, alone = (sum(result[i] for result in whole) for i in (1, 2))
    print(f"{len(programs)} programs, {both} statements alike, {alone} that only the Nave parser read, {count} damaged programs, {known} runtime operations, {len(failed)} different")
    sys.exit(bool(failed))


if __name__ == "__main__":
    main()
