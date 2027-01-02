"""Compare the mistakes that the compiler written in Nave finds with those of the C++ compiler.

Lines and messages must be the same for statements and programs with one mistake of every kind, for the programs in
the other tests, and for copies of programs with random damage to names, types, arguments, literals, operators and
capabilities. NAVE_CHECKER_DAMAGED sets how many of those, and NAVE_CHECKER_FIRST the first random seed.
-v also prints the damaged programs that differ.
"""
from concurrent.futures import ThreadPoolExecutor
import collections
import os
from pathlib import Path
import random
import re
import sys
import tempfile

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from tests.nave_parser import NAVE, ROOT, compare, run  # noqa: E402
from tests.nave_checker_cases import PROGRAMS, STATEMENTS, TEMPLATE  # noqa: E402
from tests.test_corrections import HABITS  # noqa: E402

TYPES = ["Int", "Decimal", "Bool", "Text", "List[Int]", "List[Text]", "Map[Text, Int]", "Map[Int, Text]", "T", "List[T]", "string", "Missing", "List[List[Int]]"]
LITERALS = ["1", "2.5", "true", '"a"', "[]", "[1, 2]", '["a", 1]', "List[Int]()", 'Map[Text, Int]("a": 1)', "-1", "null", "{}"]
OPERATORS = [" + ", " - ", " * ", " / ", " % ", " == ", " != ", " < ", " >= ", " and ", " or "]
WRAPPERS = ["size({})", "toText({})", "toInt({})", "toJson({})", "not {}", "-{}", "[{}]", "{}.value", "{}.ok", "{}[0]", '{}["a"]', "append({}, 1)", "keys({})", "({})", "splitText({}, \"\")", "{}.length", "Main({})"]
LINES = ["let q{} = []", "var q{} = {{}}", "var q{} = List[Int]()", "set q = append(q, 1)", "do 1 + 2", "=> 1", "=> fail \"no\"", "let q{} = try Main()", "let q{} = try Main() else error",
         "uses files", "uses console, network", "if true", "for q{} in [1, 2]", "while true", "end", "let q{} = null", "set m[\"a\"] = 1"]


def split_call(line, start):
    """The places of the arguments in the brackets that open at a place, or none."""
    depth, quoted, places, first = 0, False, [], start + 1
    for at in range(start, len(line)):
        c = line[at]
        if c == '"' and line[at - 1] != "\\":
            quoted = not quoted
        if quoted:
            continue
        depth += (c in "([") - (c in ")]")
        if depth == 1 and c == "," or depth == 0:
            places.append((first, at))
            first = at + 1
        if depth == 0:
            return places
    return []


def change(chance, line, names):
    """The line with one change to what it means."""
    kind = chance.randrange(15)
    words = [m for m in re.finditer(r'"(?:\\.|[^"\\])*"|[A-Za-z_]\w*|\d[\w.]*', line)]
    values = [m for m in words if re.match(r"[a-z_]", m[0]) and not re.match(r"let|var|set|for|in|if|else|while|end|uses|out|unit|record|not|and|or|do|try$", m[0])]
    if kind in (0, 1) and values:
        place = chance.choice(values)
        return line[:place.start()] + chance.choice(names) + line[place.end():]
    if kind == 2:
        places = list(re.finditer(r"(?:List\[|Map\[\w+, )*\b(?:Int|Decimal|Bool|Text|[A-Z])\b\]*", line))
        if places:
            place = chance.choice(places)
            return line[:place.start()] + chance.choice(TYPES) + line[place.end():]
    if kind in (3, 4):
        places = [split_call(line, m.start()) for m in re.finditer(r"[(\[]", line)]
        places = [p for p in places if p]
        if places:
            arguments = chance.choice(places)
            parts = [line[a:b].strip() for a, b in arguments]
            how = chance.randrange(5)
            at = chance.randrange(len(parts))
            if how == 0:
                del parts[at]
            elif how == 1:
                chance.shuffle(parts)
            elif how == 2:
                parts.insert(at, chance.choice(LITERALS + names))
            elif how == 3:
                parts[at] = chance.choice(names) + ": " + parts[at]
            else:
                parts[at] = chance.choice(LITERALS)
            return line[:arguments[0][0]] + ", ".join(parts) + line[arguments[-1][1]:]
    if kind in (5, 6):
        places = [m for m in words if m[0][0] in '"0123456789' or m[0] in ("true", "false")]
        if places:
            place = chance.choice(places)
            return line[:place.start()] + chance.choice(LITERALS) + line[place.end():]
    if kind == 7:
        places = list(re.finditer(r" (?:[-+*/%<>]|[=!<>]=|and|or) ", line))
        if places:
            place = chance.choice(places)
            return line[:place.start()] + chance.choice(OPERATORS) + line[place.end():]
    if kind == 8 and line.lstrip().startswith("uses "):
        return chance.choice(["", "    uses files", "    uses console, clock", "    uses network, native"])
    if kind == 9 and values:
        place = chance.choice(values)
        return line[:place.start()] + chance.choice(WRAPPERS).format(place[0]) + line[place.end():]
    if kind == 10:
        return re.sub(r"\btry ", "", line) if "try " in line else re.sub(r" = | => |=> ", lambda m: m[0] + "try ", line, count=1)
    if kind == 11:
        return re.sub(r" else .*", "", line) if "try " in line else re.sub(r"^(\s*)(let|var|set) ", lambda m: m[1] + chance.choice(["let ", "var ", "set ", "let error = "]), line)
    if kind == 12 and words:
        place = chance.choice(words)
        at = chance.randrange(len(place[0]))
        return line[:place.start()] + place[0][:at] + place[0][at + 1:] + line[place.end():]
    if kind == 13:
        before, after = chance.choice(HABITS)
        return re.sub(before, after, line, count=1)
    return line


def damaged(source, seed):
    """One to four changes. Most keep the form of the program, so that its types are checked."""
    chance = random.Random(seed)
    lines = source.split("\n")
    names = sorted(set(re.findall(r"\b[A-Za-z_]\w*\b", re.sub(r'#.*|"(?:\\.|[^"\\])*"', "", source)))) or ["x"]
    for _ in range(chance.choice([1, 1, 2, 4])):
        for _ in range(20):
            at = chance.randrange(len(lines))
            near = sorted(set(re.findall(r"\b[a-z_]\w*\b", "\n".join(lines[max(0, at - 12):at + 4])))) or names
            kind = chance.randrange(12)
            if kind == 0:
                indent = re.match(r" *", lines[at])[0]
                lines.insert(at + chance.randrange(2), indent + chance.choice(LINES).format(chance.randrange(2)))
                break
            if kind == 1 and lines[at].strip():
                del lines[at]
                break
            now = change(chance, lines[at], near if chance.randrange(4) else names)
            if now != lines[at] and not lines[at].lstrip().startswith("#"):
                lines[at] = now
                break
        lines = lines or [""]
    return "\n".join(lines)


def test_programs(folder):
    """Writes the programs that stand in the shell tests to a directory for each of them."""
    for path in sorted((ROOT / "tests").glob("*.sh")):
        for number, match in enumerate(re.finditer(r"^(.*)<<'(\w+)'.*\n((?:.*\n)*?)\2\n", path.read_text(), re.M)):
            if re.search(r"^(export )?(unit|record|test) ", match[3], re.M):
                place = folder / path.stem
                place.mkdir(exist_ok=True)
                name = re.search(r"([\w-]+)\.nave", match[1])
                place = place / (name[0] if name else f"program{number}.nave")
                if place.exists():
                    place = place.with_name(f"{place.stem}{number}.nave")
                place.write_text(match[3])


def main():
    count, first = int(os.environ.get("NAVE_CHECKER_DAMAGED", "1500")), int(os.environ.get("NAVE_CHECKER_FIRST", "1"))
    with tempfile.TemporaryDirectory() as name, ThreadPoolExecutor(min(8, os.cpu_count() or 1)) as pool:
        folder = Path(name)
        checker = folder / "checker"
        run([NAVE, "build", ROOT / "compiler/syntax.nave", "-o", checker, "--allow", "files"])
        # Copies of the programs, so that damaged ones stand beside the files that they import.
        for path in (path for top in ("examples", "std", "benchmarks", "docs", "compiler") for path in (ROOT / top).rglob("*.nave")):
            copy = folder / path.relative_to(ROOT)
            copy.parent.mkdir(parents=True, exist_ok=True)
            copy.write_bytes(path.read_bytes())
        cases = folder / "cases"
        cases.mkdir()
        test_programs(cases)
        for number, text in enumerate(PROGRAMS):
            (cases / f"program{number}.nave").write_text(text)
        for number, statement in enumerate(STATEMENTS):
            (cases / f"statement{number}.nave").write_text(TEMPLATE.replace("    STATEMENT\n", "".join(f"    {line}\n" for line in statement.split("\n"))))
        whole = sorted(cases.rglob("*.nave"))
        small = [path for path in sorted(folder.rglob("*.nave")) if path.stat().st_size < 20000 and not path.name.startswith("statement")]
        kinds = collections.Counter()

        def check(path):
            try:
                return compare(checker, path)[0]
            except RuntimeError as error:
                return [str(error)]

        def known(path):
            for line in run([checker, path, ROOT / "std"]).splitlines():
                if line.startswith(("problem ", "mistake ")):
                    kinds[re.sub(r'"[^"]*"|[\w.]*[A-Z_\d.][\w.]*(\[.*?\]+)?', "_", line.split(": ", 1)[1])[:40]] += 1
            return check(path)

        def broken(seed):
            path = small[seed * 7919 % len(small)]
            copy = path.with_name(f"{path.stem}__{seed}.nave")
            copy.write_text(damaged(path.read_text(), seed))
            wrong = check(copy)
            if wrong and "-v" in sys.argv:
                wrong.append(copy.read_text())
            copy.unlink()
            return wrong

        results = list(zip([path.name + ": " + path.read_text() if path.name.startswith("statement") and "-v" in sys.argv else path.name for path in whole], pool.map(known, whole)))
        seeds = range(first, first + count)
        results += [(f"{small[seed * 7919 % len(small)].relative_to(folder)} damaged by {seed}", wrong) for seed, wrong in zip(seeds, pool.map(broken, seeds))]
    failed = [result for result in results if result[1]]
    for label, wrong in failed[:int(os.environ.get("SHOW", "12"))]:
        print(label, *wrong[:3], *(wrong[3:] if "-v" in sys.argv else []), sep="\n    ")
    print(f"{len(whole)} programs of tests, with {sum(kinds.values())} mistakes of about {len(kinds)} kinds, {count} damaged programs, {len(failed)} different")
    sys.exit(bool(failed))


if __name__ == "__main__":
    main()
