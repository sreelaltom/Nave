"""Run random programs with loops, lists and maps on both backends and in Python.

They use more values than there are registers, divide by constants, and change lists and
maps that other names may also refer to, which must never notice.
"""
import json
import os
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import random
import subprocess
import tempfile
import unittest

root = Path(__file__).resolve().parents[1]
nave = Path(os.environ.get("NAVE", root / "build/nave"))
DIVISORS = [1, -1, 2, -2, 3, -3, 5, 7, 10, 12, 64, -64, 100, 641, 1000, 2**31, 2**31 - 1, -2**31, 2**32, 2**33 + 1, 10**18, 2**62, -2**62, 2**63 - 1]
UNITS = """import "std/collections.nave" as items
unit At
    list: List[Int]
    at: Int
    out Int
    if size(list) == 0 or at == -9223372036854775807 - 1
        => -1
    end
    if at < 0
        => list[-at % size(list)]
    end
    => list[at % size(list)]
end
unit Many
    a: Int
    b: Decimal
    c: Int
    d: Int
    e: Int
    f: Int
    g: Int
    h: Int
    i: Decimal
    out Int
    => a - c * 3 + d - e * 5 + f - g * 7 + h * 11 + toInt(b - i)
end
unit Longer
    list: List[Int]
    value: Int
    out List[Int]
    => append(append(list, value), size(list))
end
unit Down
    n: Int
    total: Int
    step: Int
    out Int
    if n <= 0
        => total
    end
    => Down(n - 1, step, total + n * step)
end
"""
PYTHON = """
def wrap(n): return (n + 2**63) % 2**64 - 2**63
def div(a, b):
    q = abs(a) // abs(b)
    return wrap(-q if (a < 0) != (b < 0) else q)
def mod(a, b): return wrap(a - div(a, b) * b) if (a, b) != (-2**63, -1) else 0
def At(list, at):
    if not list or at == -2**63: return -1
    return list[mod(abs(at), len(list))]
def Many(a, b, c, d, e, f, g, h, i): return wrap(a - c * 3 + d - e * 5 + f - g * 7 + h * 11 + int(b - i))
def Longer(list, value): return list + [value, len(list)]
def Down(n, total, step):
    while n > 0: n, total, step = n - 1, step, wrap(total + n * step)
    return total
"""


class Generator:
    """Statements are written in both languages at once."""

    def __init__(self, seed):
        self.random = random.Random(seed)
        self.nave, self.python, self.count = [], [], 0

    def line(self, depth, nave, python):
        self.nave.append("    " * depth + nave)
        if python:
            self.python.append("    " * depth + python)

    def number(self, names, depth=2):
        pick = self.random
        if depth == 0 or pick.random() < 0.2:
            value = pick.choice(names["I"]) if pick.random() < 0.8 else str(pick.choice([0, 1, 2, 5, 9, 1000, 2**31, 2**40]))
            return value, value
        kind = pick.randrange(12)
        a, pa = self.number(names, depth - 1)
        if kind < 4:
            b, pb = self.number(names, depth - 1)
            sign = pick.choice("+-*")
            return f"({a} {sign} {b})", f"wrap({pa} {sign} {pb})"
        if kind < 7:
            by = pick.choice(DIVISORS)
            return (f"({a} / ({by}))", f"div({pa}, {by})") if pick.random() < 0.5 else (f"({a} % ({by}))", f"mod({pa}, {by})")
        if kind == 7:
            b, pb = self.number(names, 0)
            return f"({a} / ({b} % 1000 * 2 + 1))", f"div({pa}, mod({pb}, 1000) * 2 + 1)"
        if kind == 8:
            return f"Down({a} % 5, {names['I'][0]}, {names['I'][-1]})", f"Down(mod({pa}, 5), {names['I'][0]}, {names['I'][-1]})"
        if kind == 9:
            given = [pick.choice(names["I"]) for _ in range(7)]
            one, two = pick.choice(names["D"]), pick.choice(names["D"])
            whole = ", ".join([given[0], one, *given[1:], two])
            return f"Many({whole})", f"Many({whole})"
        if kind == 10:
            m = pick.choice(names["M"])
            return f"get({m}, {a} % 7, size({m}))", f"{m}.get(mod({pa}, 7), len({m}))"
        l = pick.choice(names["L"])
        return f"At({l}, {a})", f"At({l}, {pa})"

    def condition(self, names):
        pick = self.random
        (a, pa), (b, pb), sign = self.number(names, 1), self.number(names, 1), pick.choice(["==", "!=", "<", "<=", ">", ">="])
        if pick.random() < 0.3:
            x, y = pick.choice(names["D"]), pick.choice(names["D"])
            word = pick.choice(["and", "or"])
            return f"{a} {sign} {b} {word} not ({x} < {y})", f"{pa} {sign} {pb} {word} not ({x} < {y})"
        return f"{a} {sign} {b}", f"{pa} {sign} {pb}"

    def block(self, names, changing, depth, size, loops):
        names = {kind: list(known) for kind, known in names.items()}
        pick, start = self.random, len(self.python)
        own = lambda kind: [name for name in names[kind] if name in changing]
        for _ in range(size):
            kind = pick.randrange(18)
            if kind < 4:
                name, (a, pa) = pick.choice(own("I")), self.number(names)
                self.line(depth, f"set {name} = {a}", f"{name} = {pa}")
            elif kind == 4:
                name, other, number = pick.choice(own("D")), pick.choice(names["D"]), pick.choice(names["I"])
                self.line(depth, f"set {name} = ({name} - {other}) * 0.5 + {number} % 100", f"{name} = ({name} - {other}) * 0.5 + mod({number}, 100)")
            elif kind in (5, 6):
                name, (a, pa) = pick.choice(own("L")), self.number(names, 1)
                self.line(depth, f"set {name} = append({name}, {a})", f"{name} = {name} + [{pa}]")
            elif kind == 7:
                name, other = pick.choice(own("L")), pick.choice(names["L"])
                text = pick.choice([other, f"Longer({other}, {names['I'][0]})", f"[{names['I'][1]}, {names['I'][-1]}]", "List[Int]()", f"append({other}, 4)"])
                python = f"{other} + [4]" if text.startswith("append") else "[]" if text == "List[Int]()" else text
                self.line(depth, f"set {name} = {text}", f"{name} = {python}")
            elif kind == 8:
                rows, other = pick.choice(own("R")), pick.choice(names["L"])
                self.line(depth, f"set {rows} = append({rows}, {other})", f"{rows} = {rows} + [{other}]")
            elif kind in (9, 10):
                name, (a, pa), (b, pb) = pick.choice(own("M")), self.number(names, 1), self.number(names, 1)
                if pick.random() < 0.75:
                    self.line(depth, f"set {name} = put({name}, {a} % 7, {b})", f"{name} = {{**{name}, mod({pa}, 7): {pb}}}")
                else:
                    self.line(depth, f"set {name} = remove({name}, {a} % 7)", f"{name} = {{k: v for k, v in {name}.items() if k != mod({pa}, 7)}}")
            elif kind == 11:
                name, other = pick.choice(own("M")), pick.choice(names["M"])
                self.line(depth, f"set {name} = {other}", f"{name} = {other}")
            elif kind == 12:
                self.count += 1
                type, word = pick.choice("ILLMM"), pick.choice(["let", "var", "var"])
                name = f"n{self.count}"
                text, python = self.number(names) if type == "I" else ("List[Int]()", "[]") if type == "L" else ("Map[Int, Int]()", "{}")
                self.line(depth, f"{word} {name} = {text}", f"{name} = {python}")
                names[type].append(name)
                if word == "var":
                    changing = changing | {name}
            elif kind in (13, 14) and loops < 3:
                self.count += 1
                name = f"k{self.count}"
                inner = {**names, "I": names["I"] + [name]}
                if pick.random() < 0.7:
                    low, high = pick.randrange(-2, 2), pick.choice(["3", "5", f"{names['I'][0]} % 6"])
                    self.line(depth, f"for {name} in items.RangeInt({low}, {high})", f"for {name} in range({low}, {high if high.isdigit() else 'mod(' + names['I'][0] + ', 6)'}):")
                else:
                    l = pick.choice(names["L"])
                    # Lists can grow in the loop, but it goes over the list as it was.
                    self.line(depth, f"for {name} in items.SliceInt({l}, 0, 5)", f"for {name} in list({l}[:5]):")
                self.block(inner, changing, depth + 1, pick.randint(1, 5), loops + 1)
                self.line(depth, "end", "")
            elif kind == 15 and loops < 3:
                self.count += 1
                name, (a, pa) = f"w{self.count}", self.number(names, 1)
                more, python = self.condition(names) if pick.random() < 0.5 else ("", "")
                # Only the line below changes the count, so the loop ends.
                self.line(depth, f"var {name} = {a} % 6", f"{name} = mod({pa}, 6)")
                self.line(depth, f"while {name} > 0" + (f" and ({more})" if more else ""), f"while {name} > 0" + (f" and ({python})" if more else "") + ":")
                inner, last = {**names, "I": names["I"] + [name]}, pick.random() < 0.5
                if not last: self.line(depth + 1, f"set {name} = {name} - 1", f"{name} = {name} - 1")
                self.block(inner, changing, depth + 1, pick.randint(1, 5), loops + 1)
                if last: self.line(depth + 1, f"set {name} = {name} - 1", f"{name} = {name} - 1")
                self.line(depth, "end", "")
            elif kind == 16:
                # Short choices between two numbers are compiled without a jump.
                name, (text, python) = pick.choice(own("I")), self.condition(names)
                self.line(depth, f"if {text}", f"if {python}:")
                for last in (False, True):
                    other, by = pick.choice(names["I"]), pick.randrange(-3, 9)
                    value, same = pick.choice([(f"{other} / 2", f"div({other}, 2)"), (f"{other} * ({by}) + 1", f"wrap({other} * {by} + 1)"),
                                               (f"{other} - {name}", f"wrap({other} - {name})"), (str(by), str(by)), (other, other)])
                    self.line(depth + 1, f"set {name} = {value}", f"{name} = {same}")
                    if not last: self.line(depth, "else", "else:")
                self.line(depth, "end", "")
            else:
                text, python = self.condition(names)
                self.line(depth, f"if {text}", f"if {python}:")
                self.block(names, changing, depth + 1, pick.randint(1, 2), loops)
                if pick.random() < 0.4:
                    self.line(depth, "else", "else:")
                    self.block(names, changing, depth + 1, pick.randint(1, 3), loops)
                self.line(depth, "end", "")
        if len(self.python) == start:
            self.line(depth, "set i0 = i0", "i0 = i0")

    def program(self):
        pick = self.random
        names = {"I": [f"i{i}" for i in range(pick.choice([2, 5, 12]))], "D": ["d0", "d1", "d2"], "L": ["l0", "l1", "l2"], "R": ["r0", "r1"], "M": ["m0", "m1"]}
        empty = {"L": ("List[Int]()", "[]"), "R": ("List[List[Int]]()", "[]"), "M": ("Map[Int, Int]()", "{}")}
        self.python.append("def main():")
        for kind, known in names.items():
            for name in known:
                number = str(pick.choice([0, 1, 7, 12345, 2**40])) if kind == "I" else str(pick.choice([0.5, 2.25, -1.0]))
                nave, python = empty.get(kind, (number, number))
                self.line(1, f"var {name} = {nave}", f"{name} = {python}")
        every = [name for known in names.values() for name in known]
        self.block(names, frozenset(every), 1, pick.randint(6, 16), 0)
        shown = ", ".join(f"{name}: {name}" for name in every if name[0] != "d")
        self.line(1, f"=> toJson({shown}) + toText(d0, 6) + toText(d1, 6) + toText(d2, 6)",
                  "return json.dumps({" + ", ".join(f'"{name}": {name}' for name in every if name[0] != "d") + '}, separators=(",", ":")) + f"{d0:.6f}{d1:.6f}{d2:.6f}"')
        space = {"json": json}
        exec(PYTHON + "\n".join(self.python), space)
        return UNITS + "unit Main\n    out Text\n" + "\n".join(self.nave) + "\nend\n", space["main"]() + "\n"


@unittest.skipUnless(nave.exists(), "build the compiler with make first")
class RandomLoopTests(unittest.TestCase):
    def test_random_loops(self):
        """NAVE_RANDOM_PROGRAMS sets how many programs to try."""
        count, first = int(os.environ.get("NAVE_RANDOM_PROGRAMS", "60")), int(os.environ.get("NAVE_RANDOM_FIRST", "0"))
        with tempfile.TemporaryDirectory() as name:
            directory = Path(name)
            (directory / "std").symlink_to(root / "std")

            def run(seed, source, backend):
                path, app = directory / f"{seed}{backend}.nave", directory / f"{seed}{backend}"
                path.write_text(source)
                built = subprocess.run([nave, "build", path, "--backend", backend, "-o", app], capture_output=True, text=True)
                if built.returncode:
                    return [built.stderr]
                return [(done.stdout, done.stderr) for done in
                        (subprocess.run([app], capture_output=True, text=True, timeout=60, env={**os.environ, "NAVE_GC_STRESS": stress}) for stress in ("", "3"))]

            with ThreadPoolExecutor(8) as pool:
                jobs = []
                for seed in range(first, first + count):
                    source, expected = Generator(seed).program()
                    # Compiling C takes longer, and both backends share the checks before.
                    for backend in ("native", "c") if seed % 4 == 0 else ("native",):
                        jobs.append((seed, backend, expected, pool.submit(run, seed, source, backend)))
                for seed, backend, expected, job in jobs:
                    with self.subTest(seed=seed, backend=backend):
                        self.assertEqual(job.result(), [(expected, "")] * 2)


if __name__ == "__main__":
    unittest.main()
