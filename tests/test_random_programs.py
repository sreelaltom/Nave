"""Run random programs on both backends and compare them with the values Python computes."""
import math
import os
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import random
import struct
import subprocess
import tempfile
import unittest

nave = Path(__file__).resolve().parents[1] / "build/nave"
NAMES = {"I": "Int", "D": "Decimal", "B": "Bool", "T": "Text"}
INTS = [0, 1, 2, 3, -1, -2, 7, 10, 63, 64, 255, 2**31 - 1, 2**31, -2**31, 2**53, 2**62, 2**63 - 1, -2**63]
DECIMALS = [0.0, 0.5, 1.0, -1.5, 2.25, 1e10, -3.0, 1e-3, 123.456]
TEXTS = ["", "a", "b", "ab", "é", "zz", "A b"]
UNITS = """unit F
    a: Int
    b: Decimal
    c: Int
    d: Bool
    e: Int
    out Int
    if d
        => a - e
    else if b > 0
        => c + 1
    end
    => c
end
unit G
    c: Bool
    x: Decimal
    i: Int
    y: Decimal
    out Decimal
    if c
        => x
    end
    => y - i
end
unit H
    a: Text
    c: Bool
    b: Text
    out Text
    if c
        => a
    end
    => b + "-"
end
"""


def wrap(value):
    return (value + 2**63) % 2**64 - 2**63


def divide(a, b):
    quotient = abs(a) // abs(b)
    return -quotient if (a < 0) != (b < 0) else quotient


def decimal_text(value):
    """The digits Python chooses, in Nave's notation."""
    if value != value or math.isinf(value):
        return str(value)
    if value == int(value) and abs(value) < 1e17:
        return f"{value:.0f}"
    text = repr(value)
    if "e" not in text and abs(value) >= 1e-4:
        return text
    digits, exponent = (text.split("e") + ["0"])[:2] if "e" in text else f"{value:.{len(text.lstrip('-0.')) - 1}e}".split("e")
    exponent = int(exponent)
    return f"{digits.removesuffix('.0')}e{'-' if exponent < 0 else '+'}{abs(exponent):02}"


class Generator:
    """Each method returns source text with the value it must have."""

    def __init__(self, seed):
        self.random = random.Random(seed)
        self.count = 0

    def literal(self, kind):
        value = self.random.choice({"I": INTS, "D": DECIMALS, "B": [True, False], "T": TEXTS}[kind])
        if kind == "T":
            return f'"{value}"', value
        text = str(value).lower()
        return (f"({text})" if text[0] == "-" else text), value

    def value(self, kind, depth, names):
        pick = self.random
        if depth <= 0 or pick.random() < 0.15:
            known = [(name, value) for name, (type, value) in names.items() if type == kind]
            return pick.choice(known) if known and pick.random() < 0.75 else self.literal(kind)
        give = lambda wanted: self.value(wanted, depth - 1, names)
        return getattr(self, "value_" + kind)(pick, give)

    def value_I(self, pick, give):
        kind = pick.choice(["+", "-", "*", "/", "%", "neg", "size", "call", "toInt", "index"])
        if kind in "+-*/%":
            (a, x), (b, y) = give("I"), give("I")
            if kind in "/%":
                if not y:
                    return a, x
                quotient = divide(x, y)
                return f"({a} {kind} {b})", wrap(quotient if kind == "/" else x - quotient * y)
            return f"({a} {kind} {b})", wrap({"+": x + y, "-": x - y, "*": x * y}[kind])
        if kind == "neg":
            a, x = give("I")
            return f"(-{a})", wrap(-x)
        if kind == "size":
            a, x = give("T")
            return f"size({a})", len(x)
        if kind == "toInt":
            a, x = give("D")
            return (f"toInt({a})", int(x)) if abs(x) < 9e18 else self.literal("I")
        if kind == "index":
            items = [give("I") for _ in range(pick.randint(1, 4))]
            at = pick.randrange(len(items))
            return f"[{', '.join(text for text, _ in items)}][{at}]", items[at][1]
        (a, x), (b, y), (c, z), (d, test), (e, last) = (give(kind) for kind in "IDIBI")
        return f"F({a}, {b}, {c}, {d}, {e})", wrap(x - last if test else z + 1 if y > 0 else z)

    def value_D(self, pick, give):
        kind = pick.choice(["+", "-", "*", "/", "neg", "mixed", "call"])
        a, x = give("D")
        if kind == "neg":
            return f"(-{a})", -x
        if kind == "mixed":
            b, y = give("I")
            return f"({a} + {b})", x + float(y)
        b, y = give("D")
        if kind == "call":
            (c, test), (i, n) = give("B"), give("I")
            return f"G({c}, {a}, {i}, {b})", x if test else y - float(n)
        if kind == "/" and not y:
            return a, x
        result = {"+": lambda: x + y, "-": lambda: x - y, "*": lambda: x * y, "/": lambda: x / y}[kind]()
        return (f"({a} {kind} {b})", result) if math.isfinite(result) else (a, x)

    def value_B(self, pick, give):
        kind = pick.choice(["II", "DD", "TT", "DI", "and", "or", "not", "!="])
        if kind == "not":
            a, x = give("B")
            return f"(not {a})", not x
        if kind in ("and", "or", "!="):
            (a, x), (b, y) = give("B"), give("B")
            return f"({a} {kind} {b})", {"and": x and y, "or": x or y, "!=": x != y}[kind]
        (a, x), (b, y) = give(kind[0]), give(kind[1])
        if kind == "DI":
            y = float(y)
        if kind == "TT":
            x, y = x.encode(), y.encode()
        sign = pick.choice(["==", "!=", "<", "<=", ">", ">="])
        return f"({a} {sign} {b})", {"==": x == y, "!=": x != y, "<": x < y, "<=": x <= y, ">": x > y, ">=": x >= y}[sign]

    def value_T(self, pick, give):
        kind = pick.choice(["+", "I", "B", "D", "call"])
        a, x = give("T" if kind in ("+", "call") else kind)
        if kind in "IB":
            return f"toText({a})", str(x).lower()
        if kind == "D":
            return f"toText({a})", decimal_text(x)
        b, y = give("T")
        if kind == "+":
            return f"({a} + {b})", x + y
        c, test = give("B")
        return f"H({a}, {c}, {b})", x if test else y + "-"

    def block(self, names, mutable, indent, depth, size):
        lines = []
        for _ in range(size):
            choice, kind = self.random.random(), self.random.choice("IDBT")
            changeable = [name for name in names if name in mutable]
            if choice < 0.45:
                self.count += 1
                name, word = f"v{self.count}", self.random.choice(["let", "var"])
                text, value = self.value(kind, 4, names)
                lines.append(f"{indent}{word} {name} = {text}")
                names[name] = (kind, value)
                if word == "var":
                    mutable.add(name)
            elif choice < 0.7 and changeable:
                name = self.random.choice(changeable)
                text, value = self.value(names[name][0], 4, names)
                lines.append(f"{indent}set {name} = {text}")
                names[name] = (names[name][0], value)
            elif depth:
                text, test = self.value("B", 3, names)
                taken = []
                for word in (f"if {text}", "else"):
                    inner = dict(names)
                    lines += [indent + word] + self.block(inner, set(mutable), indent + "    ", depth - 1, 2)
                    taken.append(inner)
                lines.append(indent + "end")
                for name in names:
                    names[name] = taken[0 if test else 1][name]
        return lines

    def program(self):
        source, calls, expected = UNITS, [], []
        for number in range(25):
            inputs = [(kind, *self.literal(kind)) for kind in self.random.choices("IDBT", k=self.random.randint(0, 7))]
            names = {f"p{i}": (kind, value) for i, (kind, _, value) in enumerate(inputs)}
            body = self.block(names, set(), "    ", 2, self.random.randint(1, 6))
            output = self.random.choice("IDBT")
            text, value = self.value(output, 5, names)
            source += "\n".join([f"unit U{number}"] + [f"    p{i}: {NAMES[kind]}" for i, (kind, _, _) in enumerate(inputs)]
                                + [f"    out {NAMES[output]}"] + body + [f"    => {text}", "end", ""])
            call = f"U{number}({', '.join(text for _, text, _ in inputs)})"
            calls.append(call if output == "T" else f"toText({call})")
            expected.append(value if output == "T" else decimal_text(value) if output == "D" else str(value).lower())
        return source + f'unit Main\n    out List[Text]\n    => [{", ".join(calls)}]\nend\n', "[" + ", ".join(expected) + "]\n"


@unittest.skipUnless(nave.exists(), "build the compiler with make first")
class RandomProgramTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.dir = Path(directory.name)

    def run_program(self, name, source, backend):
        path = self.dir / f"{name}.nave"
        path.write_text(source)
        done = subprocess.run([nave, "run", path, "--backend", backend], capture_output=True, text=True)
        return done.stdout, done.stderr

    def test_random_programs(self):
        """NAVE_RANDOM_PROGRAMS sets how many programs to try."""
        count = int(os.environ.get("NAVE_RANDOM_PROGRAMS", "24"))
        with ThreadPoolExecutor(4) as pool:
            jobs = []
            for seed in range(count):
                source, expected = Generator(seed).program()
                for backend in ("native", "c"):
                    jobs.append((seed, backend, expected, pool.submit(self.run_program, f"{seed}{backend}", source, backend)))
            for seed, backend, expected, job in jobs:
                with self.subTest(seed=seed, backend=backend):
                    self.assertEqual(job.result(), (expected, ""))

    def test_decimal_digits(self):
        """Decimals have the fewest digits that read back as the same number."""
        pick = random.Random(5)
        values = [0.0, -0.0, 1e15, 1e16, 1e17, 123456789012345678.0, 999999999999999.9, 1e-4, 9.999e-5, 5e-324, 2.2250738585072014e-308, 1.7976931348623157e308]
        values += [round(pick.uniform(-1e6, 1e6), pick.randrange(9)) for _ in range(3000)]
        values += [pick.choice([-1, 1]) * pick.random() * 10.0 ** pick.randrange(-12, 19) for _ in range(3000)]
        while len(values) < 9000:
            value = struct.unpack("d", pick.randbytes(8))[0]
            if math.isfinite(value):
                values.append(value)
        data = self.dir / "values.txt"
        data.write_text("\n".join(map(repr, values)))
        (self.dir / "std").symlink_to(nave.parents[1] / "std")
        source = """import "std/fs.nave" as fs
import "std/text.nave" as text
unit Main
    path: Text
    uses files
    out Text
    let input = fs.Read(path)
    var lines = List[Text]()
    for line in text.Lines(input.value)
        set lines = append(lines, toText(text.ParseDecimal(line).value))
    end
    => joinText(lines, "\\n")
end
"""
        (self.dir / "digits.nave").write_text(source)
        for backend in ("native", "c"):
            done = subprocess.run([nave, "run", self.dir / "digits.nave", "--backend", backend, data], capture_output=True, text=True)
            self.assertEqual(done.stderr, "")
            results = done.stdout.splitlines()
            self.assertEqual(len(results), len(values))
            for value, text in zip(values, results):
                self.assertEqual(float(text), value)
                # Near powers of two, two texts can have the fewest digits.
                self.assertEqual(len(text), len(decimal_text(value)), f"{text} for {value!r}")


if __name__ == "__main__":
    unittest.main()
