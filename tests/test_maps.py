"""Compare maps with Python dictionaries under random changes, also to older versions of a map."""
import json
import os
from pathlib import Path
import random
import subprocess
import tempfile
import unittest

root = Path(__file__).resolve().parents[1]
nave = root / "build/nave"
# Each line of the input is a version to change, an action, a key and a value.
PROGRAM = """import "std/fs.nave" as fs
import "std/text.nave" as text
unit Key
    text: Text
    out KEY
    => READ
end
unit Show
    map: Map[KEY, VALUE]
    key: KEY
    out Text
    var found = "-"
    if has(map, key)
        set found = toJson(map[key])
    end
    => toJson(map) + toText(size(map)) + toJson(keys(map)) + found + toJson(get(map, key, VALUEOF(0)))
end
unit Main
    path: Text
    uses files
    out Text
    let input = fs.Read(path)
    var versions = [Map[KEY, VALUE]()]
    var output = List[Text]()
    for line in text.Lines(input.value)
        let parts = splitText(line, "|")
        let map = versions[text.ParseInt(parts[0]).value]
        let key = Key(parts[2])
        var next = remove(map, key)
        if parts[1] == "put"
            set next = put(map, key, VALUEOF(text.ParseInt(parts[3]).value))
        end
        set versions = append(versions, next)
        set output = append(output, Show(next, key) + Show(map, key))
    end
    => joinText(output, "\\n")
end
"""
VALUES = {
    "Int": ("unit Value\n    number: Int\n    out Int\n    => number\nend\n", lambda n: n),
    "Item": ("record Item\n    name: Text\n    parts: List[Int]\n    good: Bool\n    inner: Map[Int, Item]\nend\n"
             'unit Value\n    number: Int\n    out Item\n    => Item("n" + toText(number), [number, 1], number % 2 == 0, Map[Int, Item]())\nend\n',
             lambda n: {"name": f"n{n}", "parts": [n, 1], "good": n % 2 == 0, "inner": {}}),
}


@unittest.skipUnless(nave.exists(), "build the compiler with make first")
class MapTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.dir = Path(directory.name)

    def compare(self, seed, key_type, value_type, stress=""):
        pick = random.Random(seed)
        alphabet = ["", "a", "aa", "é", "longer key here", "x" * 40] + [f"key{i}" for i in range(20)] if key_type == "Text" \
            else [0, 1, -1, 2**63 - 1, -2**63] + list(range(100, 120))
        unit, value = VALUES[value_type]
        show = lambda data: json.dumps(data, separators=(",", ":"), ensure_ascii=False)
        versions, lines, expected = [{}], [], []
        for _ in range(250):
            # Mostly the newest map, sometimes an older one.
            source = len(versions) - 1 if pick.random() < 0.85 else pick.randrange(len(versions))
            key, number = pick.choice(alphabet), pick.randrange(1000)
            before = versions[source]
            after = dict(before)
            action = "put" if pick.random() < 0.7 else "remove"
            if action == "put":
                after[key] = value(number)
            else:
                after.pop(key, None)
            versions.append(after)
            lines.append(f"{source}|{action}|{key}|{number}")
            text = ""
            for data in (after, before):
                text += show({str(k): v for k, v in data.items()}) + str(len(data)) + show(list(data))
                text += (show(data[key]) if key in data else "-") + show(data.get(key, value(0)))
            expected.append(text)
        program = PROGRAM.replace("VALUEOF", "Value").replace("KEY", key_type).replace("VALUE", value_type)
        program = program.replace("READ", "text" if key_type == "Text" else "NUMBER")
        if key_type == "Int":
            # The input of Key hides the module in that unit.
            program = program.replace("    text: Text\n    out Int\n    => NUMBER", "    digits: Text\n    out Int\n    => text.ParseInt(digits).value")
        path, data = self.dir / "main.nave", self.dir / "input.txt"
        path.write_text(program.replace("    text: Text\n    out Text\n    => text", "    word: Text\n    out Text\n    => word") + unit)
        data.write_text("\n".join(lines))
        for backend in ("native", "c"):
            done = subprocess.run([nave, "run", path, "--backend", backend, data], capture_output=True, text=True,
                                  env=dict(os.environ, NAVE_GC_STRESS=stress))
            self.assertEqual(done.stderr, "")
            self.assertEqual(done.stdout.rstrip("\n").split("\n"), expected, (seed, backend))

    def test_random_changes(self):
        for seed, (key_type, value_type) in enumerate([(k, v) for k in ("Int", "Text") for v in VALUES]):
            with self.subTest(key=key_type, value=value_type):
                self.compare(seed, key_type, value_type)
                self.compare(seed + 10, key_type, value_type, stress="20")

    def test_large_map(self):
        """A large map keeps its order, and every key is found after growing."""
        path = self.dir / "main.nave"
        path.write_text("""import "std/collections.nave" as items
unit Main
    out List[Int]
    var map = Map[Int, Int]()
    for i in items.RangeInt(0, 200000)
        set map = put(map, i * 65536, i)
    end
    for i in items.RangeInt(0, 200000)
        if i % 3 > 0
            set map = remove(map, i * 65536)
        end
    end
    var sum = 0
    var last = -1
    var sorted = true
    for key in keys(map)
        set sorted = sorted and key > last
        set last = key
        set sum = sum + map[key]
    end
    => [size(map), sum, last / 65536, get(map, 65536, -1), size(toText(sorted))]
end
""")
        wanted = [i for i in range(200000) if i % 3 == 0]
        for backend in ("native", "c"):
            done = subprocess.run([nave, "run", path, "--backend", backend], capture_output=True, text=True)
            self.assertEqual(done.stdout + done.stderr, f"[{len(wanted)}, {sum(wanted)}, {wanted[-1]}, -1, 4]\n")


if __name__ == "__main__":
    unittest.main()
