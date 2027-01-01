"""Values are freed while programs run, and never while they are still needed.

NAVE_GC_STRESS=1 collects at every chance and overwrites what was freed.
"""
import json
import os
from pathlib import Path
import random
import resource
import subprocess
import sys
import tempfile
import unittest

root = Path(__file__).resolve().parents[1]
nave = Path(os.environ.get("NAVE", root / "build/nave"))
RECORD = """record Box
    name: Text
    items: List[Text]
    count: Int
end
unit Pick
    lists: List[List[Text]]
    at: Int
    out List[Text]
    => lists[at]
end
unit Rename
    box: Box
    name: Text
    out Box
    let longer = name + "!"
    => Box(box, name: longer)
end
# A C compiler may combine the two counters with the address of the list.
unit Weave
    source: Text
    start: Int
    before: List[Text]
    out List[Text]
    var all = before
    var position = start
    for piece in splitText(source, "")
        set position = position + 1
        set all = append(all, toText(position) + piece)
    end
    => all
end
unit Backwards
    values: List[Text]
    at: Int
    skip: Int
    all: List[Text]
    out List[Text]
    if at == 0
        => all
    end
    => Backwards(values, at - 1, skip, append(all, values[at - 1] + toText(at + skip)))
end
unit Total
    boxes: List[Box]
    out Text
    var names = List[Text]()
    for box in boxes
        for item in box.items
            set names = append(names, item + box.name)
        end
    end
    => joinText(names, "")
end
"""


def show(value):
    if isinstance(value, list):
        return "[" + ", ".join(map(show, value)) + "]"
    if isinstance(value, dict):
        return "{" + ", ".join(f"{key}: {show(item)}" for key, item in value.items()) + "}"
    return str(value)


def program(seed, steps=60):
    """A random program and the text that it should print."""
    r = random.Random(seed)
    texts, lists = ["ab", "é", "a b a", ""], [["x"], [], ["ab", "é"]]
    nested, boxes = [[["q"]], [[], ["a"]]], [{"name": "n", "items": ["i", "j"], "count": 1}] * 2
    many = [list(boxes)]
    lines = ['var t0 = "ab"', 'var t1 = "é"', 'var t2 = "a b a"', 'var t3 = ""', 'var l0 = ["x"]', "var l1 = List[Text]()",
             'var l2 = ["ab", "é"]', 'var n0 = [["q"]]', 'var n1 = [List[Text](), ["a"]]', 'var b0 = Box("n", ["i", "j"], 1)',
             "var b1 = b0", "var m0 = [b0, b1]"]
    t, l = lambda: r.randrange(4), lambda: r.randrange(3)
    for _ in range(steps):
        a, b, c, x, y, n, k = t(), t(), t(), l(), l(), r.randrange(2), r.randrange(2)
        choice = r.randrange(18)
        if choice == 0 and len(texts[a] + texts[b]) < 400:
            texts[c] = texts[a] + texts[b]; lines.append(f"set t{c} = t{a} + t{b}")
        elif choice == 1:
            lists[x] = lists[y] + [texts[a]]; lines.append(f"set l{x} = append(l{y}, t{a})")
        elif choice == 2:
            lists[x] = list(texts[a]); lines.append(f'set l{x} = splitText(t{a}, "")')
        elif choice == 3:
            lists[x] = texts[a].split("a"); lines.append(f'set l{x} = splitText(t{a}, "a")')
        elif choice == 4 and sum(map(len, lists[x])) + 2 * len(lists[x]) < 400:
            texts[a] = "-b".join(lists[x]); lines.append(f'set t{a} = joinText(l{x}, "-b")')
        elif choice == 5:
            nested[n] = nested[k] + [lists[x]]; lines.append(f"set n{n} = append(n{k}, l{x})")
        elif choice == 6:
            at = r.randrange(len(nested[n])); lists[x] = nested[n][at]; lines.append(f"set l{x} = Pick(n{n}, {at})")
        elif choice == 7:
            boxes[n] = {"name": texts[a], "items": lists[x], "count": r.randrange(99)}
            lines.append(f"set b{n} = Box(t{a}, l{x}, {boxes[n]['count']})")
        elif choice == 8:
            boxes[n] = {**boxes[k], "name": texts[a] + "!"}; lines.append(f"set b{n} = Rename(b{k}, t{a})")
        elif choice == 9:
            lists[x], texts[a] = boxes[n]["items"], boxes[n]["name"]; lines += [f"set l{x} = b{n}.items", f"set t{a} = b{n}.name"]
        elif choice == 10:
            value = r.randrange(-10**12, 10**12); texts[a] = str(value); lines.append(f"set t{a} = toText({value})")
        elif choice == 11:
            value = r.randrange(10**6) / 8; texts[a] = f"{value:.2f}"; lines.append(f"set t{a} = toText({value!r}, 2)")
        elif choice == 12 and len(many[0]) < 30:
            many[0] = many[0] + [boxes[n]]; lines.append(f"set m0 = append(m0, b{n})")
        elif choice == 13:
            texts[a] = "".join(item + box["name"] for box in many[0] for item in box["items"])
            lines.append(f"set t{a} = Total(m0)")
        elif choice == 14 and len(texts[a]) > 200:
            texts[a] = "z"; lines.append(f'set t{a} = "z"')
        elif choice == 16 and len(lists[x]) + len(texts[a]) < 100:
            start = r.randrange(-50, 5000); lists[y] = lists[x] + [str(start + i + 1) + piece for i, piece in enumerate(texts[a])]
            lines.append(f"set l{y} = Weave(t{a}, {start}, l{x})")
        elif choice == 17 and sum(map(len, lists[x])) < 2000:
            skip, size = r.randrange(999), len(lists[x])
            lists[y] = [lists[x][i] + str(i + 1 + skip) for i in reversed(range(size))]
            lines.append(f"set l{y} = Backwards(l{x}, size(l{x}), {skip}, List[Text]())")
        elif choice == 15:
            at = r.randrange(len(many[0])); boxes[n] = many[0][at]; lines.append(f"set b{n} = m0[{at}]")
    results = [f"t{i}" for i in range(4)]
    source = RECORD + "record All\n" + "".join(f"    t{i}: Text\n" for i in range(4)) + "".join(f"    l{i}: List[Text]\n" for i in range(3))
    source += "    n0: List[List[Text]]\n    n1: List[List[Text]]\n    b0: Box\n    b1: Box\n    m0: List[Box]\nend\n"
    results += ["l0", "l1", "l2", "n0", "n1", "b0", "b1", "m0"]
    source += "unit Main\n    out All\n" + "".join(f"    {line}\n" for line in lines) + f"    => All({', '.join(results)})\nend\n"
    return source, show(dict(zip(results, [*texts, *lists, *nested, *boxes, many[0]])))


@unittest.skipUnless(nave.exists(), "build the compiler with make first")
class MemoryTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.dir = Path(directory.name)
        (self.dir / "std").symlink_to(root / "std")

    def build(self, source, backend):
        (self.dir / "main.nave").write_text(source)
        app = self.dir / f"app-{backend}"
        subprocess.run([nave, "build", self.dir / "main.nave", "--backend", backend, "-o", app], check=True)
        return app

    def limited(self, app, megabytes, **options):
        limit = megabytes << 20
        return subprocess.run([app], capture_output=True, text=True, timeout=60, cwd=self.dir,
                              preexec_fn=lambda: resource.setrlimit(resource.RLIMIT_AS, (limit, limit)), **options)

    def test_random_programs(self):
        for backend, count in (("native", 150), ("c", 12)):
            for seed in range(count):
                source, expected = program(seed)
                app = self.build(source, backend)
                for stress in ("1", "3", ""):
                    environment = {**os.environ, "NAVE_GC_STRESS": stress}
                    done = subprocess.run([app], capture_output=True, text=True, errors="replace", env=environment, timeout=20)
                    self.assertEqual((done.returncode, done.stdout), (0, expected + "\n"), (backend, seed, stress, done.stderr))

    def test_libraries_under_stress(self):
        source = """import "std/fs.nave" as fs
import "std/json.nave" as json
import "std/text.nave" as text
unit Main
    uses files
    out Text
    let file = fs.Read("data.json")
    let parsed = json.Parse(file.value)
    let names = fs.ListNames(".")
    => text.Replace(json.Write(parsed.value, 0), "x", toText(size(names.value)))
end
"""
        value = [{"id": i, "name": f"é {i}\n", "on": [True, None, "a\\", 1.5]} for i in range(60)]
        (self.dir / "data.json").write_text(json.dumps(value))
        for backend in ("native", "c"):
            app = self.build(source, backend)
            for stress in ("1", "13"):
                done = subprocess.run([app], capture_output=True, text=True, errors="replace", cwd=self.dir, timeout=60,
                                      env={**os.environ, "NAVE_GC_STRESS": stress})
                self.assertEqual(done.stderr, "")
                self.assertEqual(json.loads(done.stdout), value)

    def test_long_runs_stay_small(self):
        # Together the values take several times the memory that is allowed.
        source = """import "std/collections.nave" as items
record Entry
    name: Text
    tags: List[Text]
end
unit Work
    left: Int
    last: Entry
    out Entry
    if left == 0
        => last
    end
    let name = toText(left) + " is a name that is long enough to fill the memory quickly"
    => Work(left - 1, Entry(name, splitText(name, " ")))
end
unit Main
    out Text
    let first = Work(600000, Entry("", List[Text]()))
    var long = ""
    for n in items.RangeInt(0, 20000)
        set long = long + "xy"
    end
    => first.name + toText(size(first.tags)) + toText(size(long))
end
"""
        for backend in ("native", "c"):
            done = self.limited(self.build(source, backend), 200)
            self.assertEqual((done.stdout, done.stderr), ("1 is a name that is long enough to fill the memory quickly1340000\n", ""))

    def test_exhausted_memory(self):
        source = """unit Grow
    text: Text
    out Text
    => Grow(text + text)
end
unit Main
    out Text
    => Grow("0123456789")
end
"""
        for backend in ("native", "c"):
            done = self.limited(self.build(source, backend), 300)
            self.assertEqual((done.returncode, done.stdout, done.stderr), (1, "", "nave: allocation failed\n"))

    def test_deep_recursion(self):
        # Every call holds values that only the stack refers to.
        source = """unit Down
    left: Int
    out List[Text]
    if left == 0
        => List[Text]()
    end
    let here = "level " + toText(left)
    let rest = Down(left - 1)
    => append(rest, here)
end
unit Main
    out Text
    let all = Down(20000)
    => all[0] + all[9999] + all[19999] + toText(size(all))
end
"""
        for backend in ("native", "c"):
            done = subprocess.run([self.build(source, backend)], capture_output=True, text=True,
                                  env={**os.environ, "NAVE_GC_STRESS": "500"})
            self.assertEqual(done.stdout, "level 1level 10000level 2000020000\n", done.stderr)


if __name__ == "__main__":
    if len(sys.argv) == 3:  # A longer search: first and last seed.
        for number in range(int(sys.argv[1]), int(sys.argv[2])):
            text, wanted = program(number, 120)
            with tempfile.TemporaryDirectory() as place:
                (Path(place) / "m.nave").write_text(text)
                for kind in ("native", "c") if number % 10 == 0 else ("native",):
                    subprocess.run([nave, "build", "m.nave", "--backend", kind, "-o", "m"], cwd=place, check=True)
                    for rate in ("1", "7"):
                        got = subprocess.run([f"{place}/m"], capture_output=True, text=True, env={"NAVE_GC_STRESS": rate})
                        if got.stdout != wanted + "\n":
                            sys.exit(f"seed {number} {kind} {rate}: {got.returncode} {got.stderr}\n{text}")
        print("same results")
    else:
        unittest.main()
