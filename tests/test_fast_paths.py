"""Runtime operations give the results of the Nave code that they replace or stand for.

JSON is read twice, by the runtime and by the units that explain mistakes, and both must
agree. Sorting, text and number operations are compared with Python.
"""
import json
import os
from pathlib import Path
import random
import shutil
import subprocess
import tempfile
import unittest

root = Path(__file__).resolve().parents[1]
nave = Path(os.environ.get("NAVE", root / "build/nave"))
JSON = """import "std/fs.nave" as fs
import "std/json.nave" as json
unit Show
    source: Text
    out Text
    let read = json.Parse(source)
    if not read.ok
        => read.error
    end
    => json.Write(read.value, 0) + toJson(read.value.nodes) + toJson(read.value.places)
end
unit Main
    uses files
    out Text
    let file = fs.Read("cases.txt")
    var shown = List[Text]()
    for source in splitText(file.value, "\\u0001")
        set shown = append(shown, Show(source))
    end
    => joinText(shown, "\\n")
end
""".replace("\\u0001", "~~")


def value(r, depth=0):
    kind = r.randrange(8 if depth < 4 else 6)
    if kind == 0:
        return r.choice([True, False, None])
    if kind == 1:
        return r.choice([0, -1, 7, 12.5, -0.25, 1e30, 10**15, 3e-7])
    if kind < 6:
        return "".join(r.choice(["a", "b", " ", "é", "\n", '"', "\\", "/", "😀", "\x07", "{", "]", ",", "x" * 9]) for _ in range(r.randrange(6)))
    if kind == 6:
        return [value(r, depth + 1) for _ in range(r.randrange(5))]
    return {r.choice(["id", "name", "é", 'q"', "", "a long name for a field"]): value(r, depth + 1) for _ in range(r.randrange(5))}


def cases(r, count):
    fixed = ["", " ", "1", "-", "-0", "01", "-01", "1.", ".5", "1.5e", "1e+5", "1E-2", "+1", "tru", "truex", "true", "nul", "[1,]", "[,1]", "{,}",
             '{"a"}', '{"a":}', '{"a":1,}', '{a:1}', "[1 2]", "[1]]", "[", "]", "{", "}", '"', '"a', '"\\"', '"\\x"', '"\\u12"', '"\\u0000"',
             '"\\ud83d\\ude00"', '"\\ud83d"', '"\\ud83dx"', '"\\ude00"', '"\\u00e9\\u20ac"', '"a\tb"', '"\\', "[[[[]]]]", ' { "a" : [ 1 , { } ] } ',
             "1true", '"a""b"', "true1", '{"a":1 "b":2}', '{"a" 1}', "[1}", '{"a":1]', "\\", "[\"a\\n\\t\\r\\b\\f\\/\\\\\"]", "-5", "- 5", "1e400", "null null"]
    for _ in range(count):
        text = json.dumps(value(r), ensure_ascii=r.random() < 0.5, indent=r.choice([None, None, 1]))
        if r.random() < 0.6 and text:
            at = r.randrange(len(text))
            text = r.choice([text[:at], text[:at] + text[at + 1:], text[:at] + r.choice('{}[]",:\\u0e-. t') + text[at:]])
        fixed.append(text)
    return fixed


@unittest.skipUnless(nave.exists(), "build the compiler with make first")
class FastPathTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.dir = Path(directory.name)

    def build(self, source, name, backend):
        folder = self.dir / name
        folder.mkdir(exist_ok=True)
        if not (folder / "std").exists():
            shutil.copytree(root / "std", folder / "std")
        if name == "slow":
            library = folder / "std/json.nave"
            text = library.read_text()
            self.assertIn("    if size(nodes) > 0\n", text)
            library.write_text(text.replace("    if size(nodes) > 0\n", "    if size(nodes) < 0\n"))
        (folder / "main.nave").write_text(source)
        app = folder / f"app-{backend}"
        subprocess.run([nave, "build", folder / "main.nave", "--backend", backend, "-o", app], check=True)
        return app

    def run_app(self, app, stress=""):
        done = subprocess.run([app], capture_output=True, text=True, cwd=self.dir, timeout=60, env={**os.environ, "NAVE_GC_STRESS": stress})
        self.assertEqual((done.returncode, done.stderr), (0, ""))
        return done.stdout

    def test_json(self):
        made = cases(random.Random(5), 3000)
        (self.dir / "cases.txt").write_text("~~".join(made))
        slow = self.run_app(self.build(JSON, "slow", "native")).split("\n")
        self.assertEqual(len(slow), len(made) + 1)
        for backend in ("native", "c"):
            app = self.build(JSON, "fast", backend)
            for stress in ("", "97"):
                for source, one, two in zip(made, self.run_app(app, stress).split("\n"), slow):
                    self.assertEqual(one, two, (backend, stress, source))
        readable = 0
        for source, shown in zip(made, slow):
            try:
                expected = json.loads(source)
                json.dumps(expected, ensure_ascii=False).encode()
            except ValueError:
                continue
            readable += "\x00" not in source and shown[:1] in '{["-0123456789tfn'
        self.assertGreater(readable, 1000)

    def test_sorting(self):
        r, lines, expected = random.Random(9), [], []
        sizes = [0, 1, 2, 3, 11, 12, 13, 25, 100, 599, 600, 601, 1500]
        source = """import "std/collections.nave" as items
import "std/fs.nave" as fs
import "std/text.nave" as text
unit Main
    uses files
    out Text
    let file = fs.Read("cases.txt")
    var shown = List[Text]()
    for line in splitText(file.value, "\\n")
        if text.StartsWith(line, "n")
            var numbers = List[Int]()
            for word in splitText(text.Slice(line, 2, size(line)), " ")
                if word != ""
                    set numbers = append(numbers, text.ParseInt(word).value)
                end
            end
            set shown = append(shown, toJson(items.SortInt(numbers)) + toJson(numbers))
        else
            let words = splitText(text.Slice(line, 2, size(line)), " ")
            set shown = append(shown, toJson(items.SortText(words)) + toJson(words))
        end
    end
    => joinText(shown, "\\n")
end
"""
        for size in sizes:
            for reach in (3, 10**4, 2**63 - 1):
                numbers = [r.randrange(-reach - 1, reach + 1) for _ in range(size)]
                if r.random() < 0.2:
                    numbers.sort(reverse=r.random() < 0.5)
                lines.append("n " + " ".join(map(str, numbers)))
                expected.append(json.dumps(sorted(numbers), separators=(",", ":")) + json.dumps(numbers, separators=(",", ":")))
            words = ["".join(r.choice(["a", "b", "é", "Z", "abcdefgh", "z"]) for _ in range(r.randrange(5))) for _ in range(size)] or [""]
            lines.append("t " + " ".join(words))
            expected.append("".join(json.dumps(part, ensure_ascii=False, separators=(",", ":")) for part in (sorted(words, key=str.encode), words)))
        (self.dir / "cases.txt").write_text("\n".join(lines))
        for backend in ("native", "c"):
            app = self.build(source, "fast", backend)
            for stress in ("", "7"):
                self.assertEqual(self.run_app(app, stress), "\n".join(expected) + "\n", (backend, stress))

    def test_texts(self):
        r = random.Random(3)
        alphabet = ["a", "b", "ab", "é", " ", "\t", "😀", "aaaaaaa", ""]
        text = lambda most: "".join(r.choice(alphabet) for _ in range(r.randrange(most)))
        rows, expected = [], []
        show = lambda item: str(item).lower() if isinstance(item, bool) else str(item)
        for _ in range(400):
            whole, part = text(12), text(3)
            start, length = r.randrange(-3, 12), r.randrange(-2, 9)
            number = r.choice([r.randrange(-10**k, 10**k + 1) for k in (1, 2, 5, 18)] + [-2**63, 2**63 - 1])
            rows.append(f"{json.dumps(whole, ensure_ascii=False)}, {json.dumps(part, ensure_ascii=False)}, {start}, {length}, {number}")
            space = " \t\n\r"
            pieces = whole.split(part) if part else list(whole)
            expected.append("|".join(map(show, [
                whole.find(part), part in whole, whole.startswith(part), whole.endswith(part),
                "".join(c for i, c in enumerate(whole) if start <= i < start + length), whole.lstrip(space), whole.rstrip(space), whole.strip(space),
                len(whole), "/".join(pieces), number, whole + str(number) + part + str(length) + "." + whole, whole == part, whole.encode() < part.encode()])))
        source = """import "std/text.nave" as text
unit Row
    whole: Text
    part: Text
    start: Int
    length: Int
    number: Int
    out Text
    var shown = [toText(text.IndexOf(whole, part)), toText(text.Contains(whole, part)), toText(text.StartsWith(whole, part)), toText(text.EndsWith(whole, part))]
    set shown = append(append(shown, text.Slice(whole, start, length)), text.TrimStart(whole))
    set shown = append(append(shown, text.TrimEnd(whole)), text.Trim(whole))
    set shown = append(append(shown, toText(size(whole))), joinText(splitText(whole, part), "/"))
    set shown = append(append(shown, toText(text.ParseInt(toText(number)).value)), whole + toText(number) + part + toText(length) + "." + whole)
    => joinText(append(append(shown, toText(whole == part)), toText(whole < part)), "|")
end
unit Main
    out Text
    var shown = List[Text]()
""" + "".join(f"    set shown = append(shown, Row({row}))\n" for row in rows) + '    => joinText(shown, "\\n")\nend\n'
        for backend in ("native", "c"):
            app = self.build(source, "fast", backend)
            for stress in ("", "5"):
                for row, one, two in zip(rows, self.run_app(app, stress).split("\n"), expected):
                    self.assertEqual(one, two, (backend, stress, row))


if __name__ == "__main__":
    unittest.main()
