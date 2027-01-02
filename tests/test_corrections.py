"""Check the corrections that the compiler shows for mistakes.

Real programs are damaged at random. The corrections are read from the printed
text only, as a person or model would, and put into the file. Then the lines
that had one must have no mistake, and no other line may have a new one.
NAVE_RANDOM_PROGRAMS and NAVE_RANDOM_FIRST choose how many programs and which.
"""
import os
from pathlib import Path
import random
import re
import shutil
import subprocess
import tempfile
import unittest

root = Path(__file__).resolve().parents[1]
nave = Path(os.environ.get("NAVE", root / "build/nave"))
# What people and models who know other languages write instead.
HABITS = [
    (r"^(\s*)=> (?!fail)", r"\1return "), (r"^(\s*)set (\w+) = ", r"\1\2 = "), (r"^(\s*)let ", r"\1const "), (r"^(\s*)else if ", r"\1elif "),
    (r"^(\s*)(if .*|for .*)$", r"\1\2:"), (r"\btrue\b", "True"), (r"\bfalse\b", "False"), (r"\bsize\((\w+)\)", r"len(\1)"), (r"\bsize\((\w+)\)", r"\1.length"),
    (r" and ", " && "), (r" or ", " || "), (r"\bnot ", "!"), (r" == ", " = "), (r"toText\((\w+)\)", r"\1"), (r"toText\(", "str("), (r"^(\s*)var ", r"\1let "),
    (r": Text$", ": string"), (r": Int$", ": int"), (r"^(\s*)uses \w+$", ""), (r"^import .*$", ""), (r"set (\w+) = append\(\1, (.*)\)$", r"\1.append(\2)"),
    (r'"([^"\']*)"', r"'\1'"), (r"$", ";"), (r"^(\s*)# ", r"\1// "), (r"\.(\w)(\w+)", r".\2\1"), (r"(\w)(\w)(\w+)\b", r"\2\1\3"), (r"(\w+)", ""), (r"[()]", ""),
]


def damaged(random, lines, count):
    lines = list(lines)
    for _ in range(count * 20):
        at = random.randrange(len(lines))
        before, after = random.choice(HABITS)
        places = list(re.finditer(before, lines[at]))
        if not places or not lines[at].strip():
            continue
        place = random.choice(places)
        now = lines[at][:place.start()] + place.expand(after) + lines[at][place.end():]
        if now != lines[at]:
            lines[at] = now
            count -= 1
        if not count:
            break
    return lines


def shown(text):
    """The printed mistakes as (path, line, message, old lines, new lines, whether it is corrected)."""
    found = []
    for line in text.splitlines():
        if line[:1] in " +-":
            sign, line = line[0], line[1:]
            found[-1][5] |= sign != " "
            if sign != "+":
                found[-1][3].append(line)
            if sign != "-":
                found[-1][4].append(line)
        elif not re.fullmatch(r"\d+ more", line):
            path, number, message = line.split(":", 2)
            found.append([path, int(number), message, [], [], False])
    return found


class CorrectionTest(unittest.TestCase):
    def check(self, directory, *options):
        done = subprocess.run([nave, "check", "main.nave", *options], cwd=directory, capture_output=True, text=True, timeout=20, env={**os.environ, "NAVE_CACHE": ""})
        self.assertIn(done.returncode, (0, 1), done.stderr)
        self.assertNotIn("internal error", done.stderr)
        return done

    def test_printed_corrections_hold(self):
        sources = [path for path in [*root.glob("std/*.nave"), *root.glob("examples/**/*.nave")] if 20 < len(path.read_text().splitlines()) < 500]
        count, first = int(os.environ.get("NAVE_RANDOM_PROGRAMS", "400")), int(os.environ.get("NAVE_RANDOM_FIRST", "0"))
        mistakes = corrected = 0
        for seed in range(first, first + count):
            choice = random.Random(seed)
            source = choice.choice(sources)
            with self.subTest(seed=seed, source=source.name), tempfile.TemporaryDirectory() as name:
                directory = Path(name)
                # The damaged file stands beside the files that it imports.
                for path in source.parent.glob("*.nave"):
                    shutil.copy(path, directory)
                if "../../std/" in source.read_text():
                    continue
                lines = damaged(choice, source.read_text().splitlines(), choice.choice([1, 1, 2, 5]))
                main = directory / "main.nave"
                main.write_text("\n".join(lines) + "\n")
                first_check = self.check(directory)
                found = shown(first_check.stderr)
                if re.search(r"^\d+ more$", first_check.stderr, re.M) or not found or ".nave" not in found[0][0]:
                    continue
                mistakes += len(found)
                corrected += sum(item[5] for item in found)
                # A hint may say more once the rest of the program can be read.
                expected = [(re.split("[,;] ", message)[0], old) for _, _, message, old, _, fixed in found if not fixed]
                for path, number, _, old, new, fixed in sorted(found, key=lambda item: -item[1]):
                    if not fixed:
                        continue
                    self.assertEqual(path, "main.nave")
                    if old:
                        self.assertEqual(lines[number - 1], old[0])
                    lines[number - 1:number] = new
                main.write_text("\n".join(lines) + "\n")
                after = shown(self.check(directory).stderr)
                self.assertEqual([(re.split("[,;] ", message)[0], old) for _, _, message, old, _, _ in after], expected)
                self.assertFalse(any(item[5] for item in after) and not expected)
        if count >= 100:
            self.assertGreater(corrected, mistakes // 3)
        print(f"{corrected} of {mistakes} mistakes corrected")

    def test_fix_writes_what_is_shown(self):
        with tempfile.TemporaryDirectory() as name:
            directory = Path(name)
            text = '\ufeffunit Main\r\n    out Text\r\n    let x = 5 # kept\r\n    return text.Trim(x)\r\nend\r\n'
            (directory / "main.nave").write_bytes(text.encode())
            plain = self.check(directory)
            self.assertEqual((directory / "main.nave").read_bytes(), text.encode())
            done = self.check(directory, "--fix")
            self.assertEqual(done.returncode, 0)
            self.assertTrue(done.stdout.endswith("OK\n"))
            self.assertEqual(done.stdout.replace("fixed ", "").count("+"), plain.stderr.count("+"))
            self.assertEqual((directory / "main.nave").read_bytes().decode(),
                             '\ufeffimport "std/text.nave" as text\r\nunit Main\r\n    out Text\r\n    let x = 5 # kept\r\n    => text.Trim(toText(x))\r\nend\r\n')
            self.assertEqual(self.check(directory).stdout, "OK\n")

    def test_a_guess_that_moves_the_mistake_is_not_shown(self):
        with tempfile.TemporaryDirectory() as name:
            directory = Path(name)
            (directory / "main.nave").write_text('unit Main\n    out Int\n    let total = "a"\n    let twice = totl\n    => twice * 2\nend\n')
            self.assertEqual(self.check(directory).stderr, "main.nave:4: unknown value totl, use total\n     let twice = totl\n")


if __name__ == "__main__":
    unittest.main()
