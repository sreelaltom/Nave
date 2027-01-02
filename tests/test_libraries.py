"""Compare the standard libraries with Python's implementations on random input."""
import base64
import datetime
import decimal
import json
import math
import os
from pathlib import Path
import random
import subprocess
import tempfile
import unittest
import urllib.parse

root = Path(__file__).resolve().parents[1]
nave = root / "build/nave"
IMPORTS = "".join(f'import "{root}/std/{m}.nave" as {m}\n' for m in
                  ("collections", "core", "encoding", "exact", "fs", "io", "json", "math", "text", "time", "url"))


@unittest.skipUnless(nave.exists(), "build the compiler with make first")
class LibraryTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.dir = Path(directory.name)
        (self.dir / "std").symlink_to(root / "std")
        self.random = random.Random(7)

    def each(self, unit, lines):
        """Run unit Row on every line of a file, on both backends."""
        program = self.dir / "main.nave"
        program.write_text(IMPORTS.replace(f'"{root}/', '"') + unit + """
unit Main
    path: Text
    uses files
    out Text
    let input = fs.Read(path)
    var output = List[Text]()
    for line in text.Lines(input.value)
        set output = append(output, Row(line))
    end
    => joinText(output, "\\n")
end
""")
        data = self.dir / "input.txt"
        data.write_text("\n".join(lines), newline="")
        results = []
        for backend in ("native", "c"):
            done = subprocess.run([nave, "run", program, "--backend", backend, data], capture_output=True)
            self.assertEqual((done.returncode, done.stderr), (0, b""))
            results.append(done.stdout.decode().rstrip("\n").split("\n"))
        self.assertEqual(results[0], results[1])
        self.assertEqual(len(results[0]), len(lines))
        return results[0]

    def compare(self, unit, cases):
        results = self.each(unit, [line for line, _ in cases])
        for (line, expected), actual in zip(cases, results):
            self.assertEqual(actual, expected, line)

    def bytes(self):
        return bytes(self.random.randrange(256) for _ in range(self.random.randrange(20)))

    def words(self):
        alphabet = "ab \"\\/{}[]:,é€😀\u0001\u007f\u07ff\u0800\uffff"
        return "".join(self.random.choice(alphabet) for _ in range(self.random.randrange(8)))

    def test_json_lookups_after_a_failed_parse(self):
        """A program that looks before it checks ok gets errors and does not stop."""
        unit = """
unit Row
    line: Text
    out Text
    let document = json.Parse(line).value
    let found = json.TextAt(document, "a").error + "|" + json.IntAt(document, "").error + "|" + json.TextsAt(document, "a").error
    let places = toText(size(json.Children(document, 0))) + toText(json.Find(document, "").present)
    => found + "|" + places + toText(json.Member(document, 0, "a").present)
end
"""
        self.assertEqual(self.each(unit, ["{", "x", "[1"]), ["a is missing| is missing|a is missing|0falsefalse"] * 3)

    def test_text_order(self):
        """Comparison and sorting follow code points, as in Python."""
        unit = """
unit Row
    line: Text
    out Text
    let items = json.TextsAt(json.Parse(line).value, "").value
    let a = items[0]
    let b = items[1]
    let order = [a < b, a <= b, a > b, a >= b]
    var shown = List[Text]()
    for item in collections.SortText(items)
        set shown = append(shown, json.Quote(item))
    end
    => toText(order[0]) + toText(order[1]) + toText(order[2]) + toText(order[3]) + json.Array(shown)
end
"""
        cases = []
        for _ in range(500):
            items = [self.words() for _ in range(self.random.randrange(2, 9))]
            items += self.random.sample(items, self.random.randrange(2))
            a, b = items[0], items[1]
            order = "".join(str(x).lower() for x in (a < b, a <= b, a > b, a >= b))
            cases.append((json.dumps(items, ensure_ascii=False, separators=(",", ":")), order, sorted(items)))
        for (line, order, ordered), actual in zip(cases, self.each(unit, [case[0] for case in cases])):
            split = actual.index("[")
            self.assertEqual((actual[:split], json.loads(actual[split:])), (order, ordered), line)

    def test_base64_and_hex(self):
        unit = """
unit Row
    line: Text
    out Text
    let bytes = encoding.FromHex(line)
    let encoded = encoding.ToBase64(bytes.value)
    let back = encoding.FromBase64(encoded)
    => encoded + " " + toText(back.ok) + " " + encoding.ToHex(back.value)
end
"""
        data = [self.bytes() for _ in range(300)]
        self.compare(unit, [(b.hex(), f"{base64.b64encode(b).decode()} true {b.hex()}") for b in data])

    def test_base64_rejects(self):
        cases = []
        for _ in range(500):
            text = list(base64.b64encode(self.bytes()).decode())
            for _ in range(self.random.randrange(3)):
                text.insert(self.random.randrange(len(text) + 1), self.random.choice("=A/-!"))
            text = "".join(text)
            try:
                # Python ignores some misplaced padding, so check its form too.
                ok = len(text) % 4 == 0 and "=" not in text.rstrip("=") and len(text) - len(text.rstrip("=")) < 3
                expected = "ok " + base64.b64decode(text, validate=True).hex() if ok else "error "
            except ValueError:
                expected = "error "
            cases.append((text, expected))
        self.compare("""
unit Row
    line: Text
    out Text
    let bytes = encoding.FromBase64(line)
    if bytes.ok
        => "ok " + encoding.ToHex(bytes.value)
    end
    => "error "
end
""", cases)

    def test_utf8(self):
        cases = []
        for _ in range(1500):
            data = self.words().encode() if self.random.random() < .5 else self.bytes()[:4]
            if self.random.random() < .5 and data:
                data = bytearray(data)
                data[self.random.randrange(len(data))] = self.random.choice([0x80, 0xbf, 0xc0, 0xc2, 0xe0, 0xed, 0xf0, 0xf4, 0xf5, 0x9f, 0xa0])
            data = bytes(data)
            try:
                text = data.decode()
                expected = data.hex() if "\0" not in text else "error"
            except UnicodeDecodeError:
                expected = "error"
            cases.append((data.hex(), expected))
        self.compare("""
unit Row
    line: Text
    out Text
    let bytes = encoding.FromHex(line)
    let decoded = encoding.FromUtf8(bytes.value)
    if decoded.ok
        => encoding.ToHex(encoding.ToUtf8(decoded.value))
    end
    => "error"
end
""", cases)

    def value(self, depth):
        kind = self.random.randrange(7 if depth else 5)
        if kind == 0:
            return self.words()
        if kind == 1:
            return self.random.choice([0, -1, 2**63 - 1, self.random.randrange(-1000, 1000)])
        if kind == 2:
            return self.random.choice([True, False, None])
        if kind == 3:
            return self.random.uniform(-1e6, 1e6)
        if kind == 4:
            return self.random.choice([1e300, -2.5e-7, 0.5])
        if kind == 5:
            return [self.value(depth - 1) for _ in range(self.random.randrange(4))]
        return {self.words(): self.value(depth - 1) for _ in range(self.random.randrange(4))}

    def nested(self, depth):
        """A random value as JSON text, whose objects may repeat names, and as Python reads it."""
        kind = self.random.randrange(5) if depth else 4
        if kind == 4:
            number = self.random.randrange(1000)
            return str(number), number
        items = [self.nested(depth - 1) for _ in range(self.random.choice([0, 1, 2, 5, 12]))]
        if kind < 2:
            return "[" + ",".join(text for text, _ in items) + "]", [value for _, value in items]
        names = [self.random.choice("abcdefgh") for _ in items]
        return "{" + ",".join(f'"{name}":{text}' for name, (text, _) in zip(names, items)) + "}", dict(zip(names, (v for _, v in items)))

    def test_json_paths(self):
        unit = """
unit Row
    line: Text
    out Text
    let parts = splitText(line, "|")
    let document = json.Parse(parts[0]).value
    var found = List[Text]()
    for path in splitText(parts[1], " ")
        let place = json.Find(document, path)
        if not place.present
            set found = append(found, "-")
        else
            let node = document.nodes[place.value]
            set found = append(found, node.kind + node.value + toText(size(json.Children(document, place.value))))
        end
    end
    => joinText(found, " ")
end
"""
        lines, expected = [], []
        for _ in range(300):
            text, value = self.nested(4)
            paths, answers = [], []
            for _ in range(25):
                at, path = value, []
                for _ in range(self.random.randrange(1, 6)):
                    if isinstance(at, list):
                        part = self.random.randrange(-1, len(at) + 2)
                        at = at[part] if 0 <= part < len(at) else None
                    else:
                        part = self.random.choice("abcdefgh")
                        at = at.get(part) if isinstance(at, dict) else None
                    path.append(str(part))
                    if at is None:
                        break
                paths.append(".".join(path))
                answers.append("-" if at is None else f"number{at}0" if isinstance(at, int) else None)
                if answers[-1] is None:
                    # Repeated names are all children, so count them only for arrays.
                    answers[-1] = f"array{len(at)}" if isinstance(at, list) else "object"
            lines.append(text + "|" + " ".join(paths))
            expected.append(answers)
        for line, answers, actual in zip(lines, expected, self.each(unit, lines)):
            for answer, got in zip(answers, actual.split(" "), strict=True):
                self.assertTrue(got == answer or answer == "object" and got.startswith(answer), (line, answer, got))

    def test_json_long_list(self):
        # Reading every item by its path took minutes at this size when each
        # lookup walked through the list.
        program = self.dir / "main.nave"
        program.write_text(IMPORTS.replace(f'"{root}/', '"') + """
unit Main
    path: Text
    uses files
    out Int
    let document = json.Parse(fs.Read(path).value).value
    var total = 0
    for item in json.Children(document, json.Find(document, "items").value)
        let index = toText(document.places[item])
        set total = total + json.IntAt(document, "items." + index + ".lines.1.n").value
        set total = total + json.IntAt(document, "last").value
    end
    => total
end
""")
        count = 500 if "NAVE_GC_STRESS" in os.environ else 50000
        data = self.dir / "input.json"
        data.write_text(json.dumps({"items": [{"id": i, "lines": [{"n": 0}, {"n": i}]} for i in range(count)], "last": 1}))
        done = subprocess.run([nave, "run", program, data], capture_output=True, text=True, timeout=30)
        self.assertEqual((done.stdout, done.stderr), (f"{sum(range(count)) + count}\n", ""))

    def test_json(self):
        def strict(text):
            def refuse(_):
                raise ValueError
            value = json.loads(text, parse_constant=refuse)
            # Text holds neither null characters nor unpaired surrogates.
            plain = json.dumps(value, ensure_ascii=False)
            if "\\u0000" in plain or any(0xd800 <= ord(c) < 0xe000 for c in plain):
                raise ValueError
            return value
        cases = []
        for _ in range(1500):
            text = json.dumps(self.value(3), ensure_ascii=self.random.random() < .5)
            if self.random.random() < .6 and text:
                at = self.random.randrange(len(text))
                text = text[:at] + self.random.choice(["", ",", '"', "]", "}", "0", "-", "\\", "\\u12", "\\ud83d", "e", " ", ":", "tru", "\u0002"]) + text[at + self.random.randrange(2):]
            try:
                strict(text)
                ok = True
            except ValueError:
                ok = False
            cases.append((text, ok))
        results = self.each("""
unit Row
    line: Text
    out Text
    let parsed = json.Parse(line)
    if parsed.ok
        let all = json.Write(parsed.value, 0)
        let root = parsed.value.nodes[0]
        if root.kind == "array"
            var parts = List[Text]()
            for child in json.Children(parsed.value, 0)
                set parts = append(parts, json.Write(parsed.value, child))
            end
            if json.Array(parts) != all
                => "error parts differ"
            end
        else if root.kind == "object"
            var fields = List[json.Field]()
            for child in json.Children(parsed.value, 0)
                set fields = append(fields, json.Field(parsed.value.nodes[child].key, json.Write(parsed.value, child)))
            end
            if json.Object(fields) != all
                => "error parts differ"
            end
        end
        => "ok " + all
    end
    => "error " + parsed.error
end
""", [text for text, _ in cases])
        accepted = 0
        for (text, ok), actual in zip(cases, results):
            self.assertEqual(actual.startswith("ok "), ok, (text, actual))
            if ok:
                accepted += 1
                self.assertEqual(json.loads(actual[3:]), json.loads(text), text)
        self.assertGreater(accepted, 300)
        self.assertGreater(len(cases) - accepted, 300)

    def test_time(self):
        epoch = datetime.datetime(1970, 1, 1)
        cases = []
        for _ in range(1000):
            moment = self.random.randrange(-62135596800000, 253402300800000)
            date = epoch + datetime.timedelta(milliseconds=moment)
            stamp = date.isoformat(timespec="milliseconds") + "Z"
            cases.append((str(moment), f"{stamp} {date.isoweekday()} {moment}"))
        self.compare("""
unit Row
    line: Text
    out Text
    let moment = text.ParseInt(line)
    let stamp = time.FormatMoment(moment.value)
    let back = time.ParseMoment(stamp)
    => stamp + " " + toText(time.Weekday(moment.value)) + " " + toText(back.value)
end
""", cases)
        cases = []
        for _ in range(1000):
            year, month, day = self.random.choice([1900, 2000, 2023, 2024]), self.random.randrange(14), self.random.randrange(33)
            text = f"{year:04}-{month:02}-{day:02}"
            try:
                expected = str((datetime.datetime(year, month, day) - epoch) // datetime.timedelta(milliseconds=1))
            except ValueError:
                expected = "no such date"
            cases.append((text, expected))
        self.compare("""
unit Row
    line: Text
    out Text
    let moment = time.ParseMoment(line)
    if moment.ok
        => toText(moment.value)
    end
    => moment.error
end
""", cases)

    def test_exact(self):
        context = decimal.Context(prec=60, rounding=decimal.ROUND_HALF_EVEN)
        cases = []
        for _ in range(2000):
            a, b = (decimal.Decimal(self.random.randrange(-10**self.random.randrange(1, 9), 10**8)).scaleb(-self.random.randrange(5))
                    for _ in range(2))
            if self.random.random() < .2:
                b = decimal.Decimal(self.random.choice([2, 4, 8, -5]))
            b = b or decimal.Decimal(1)
            unit = decimal.Decimal(1).scaleb(-3)
            sign = lambda text: text[1:] if set(text) <= set("-0.") else text
            values = [context.add(a, b), context.subtract(a, b), context.multiply(a, b),
                      # A fraction avoids rounding the quotient twice.
                      self.quotient(a, b, 3), a.quantize(unit.scaleb(2), context=context), a.compare(b)]
            texts = [f"{v:f}" for v in values]
            cases.append((f"{a:f} {b:f}", " ".join(sign(t) if t.startswith("-") else t for t in texts)))
        self.compare("""
unit Row
    line: Text
    out Text
    let parts = splitText(line, " ")
    let first = exact.Parse(parts[0])
    let second = exact.Parse(parts[1])
    let a = first.value
    let b = second.value
    => joinText([exact.Show(exact.Add(a, b)), exact.Show(exact.Subtract(a, b)), exact.Show(exact.Multiply(a, b)), exact.Show(exact.Divide(a, b, 3)), exact.Show(exact.Round(a, 1)), toText(exact.Compare(a, b))], " ")
end
""", cases)

    @staticmethod
    def quotient(a, b, places):
        from fractions import Fraction
        # round() of a Fraction sends halves to the even integer.
        return decimal.Decimal(round(Fraction(a) / Fraction(b) * 10**places)).scaleb(-places)

    def test_numbers(self):
        cases = []
        for _ in range(1000):
            text = self.random.choice([str(self.random.randrange(-2**63 - 5, -2**63 + 5)), str(self.random.randrange(2**63 - 5, 2**63 + 5)),
                                       str(self.random.randrange(-10**6, 10**6)), str(2**64 + self.random.randrange(9)),
                                       self.random.choice(["", "-", "+1", "1 ", "--1", "1.0", "x", "٣"])])
            try:
                valid = text.lstrip("-").isascii() and text.lstrip("-").isdigit() and text.count("-") < 2
                value = int(text) if valid else None
            except ValueError:
                value = None
            cases.append((text, str(value) if value is not None and -2**63 <= value < 2**63 else "error"))
        self.compare("""
unit Row
    line: Text
    out Text
    let number = text.ParseInt(line)
    if number.ok
        => toText(number.value)
    end
    => "error"
end
""", cases)

    def test_math(self):
        results = self.each("""
unit Row
    line: Text
    out Text
    let x = text.ParseDecimal(line)
    let v = x.value
    => joinText([toText(math.Sin(v)), toText(math.Cos(v)), toText(math.Tan(v)), toText(math.Atan(v)), toText(math.Exp(v)), toText(math.Log(v)), toText(math.Log10(v)), toText(math.Atan2(v, 2)), toText(math.PowReal(v, 1.5))], " ")
end
""", values := [repr(self.random.uniform(0.01, 50)) for _ in range(200)])
        for text, line in zip(values, results):
            x = float(text)
            expected = [math.sin(x), math.cos(x), math.tan(x), math.atan(x), math.exp(x), math.log(x), math.log10(x), math.atan2(x, 2), x ** 1.5]
            self.assertEqual([float(v) for v in line.split()], expected, text)

    def test_urls(self):
        draw = lambda letters, most: "".join(self.random.choice(letters) for _ in range(self.random.randint(0, most)))
        self.compare("""
unit Row
    line: Text
    out Text
    => url.Encode(line) + " " + url.Decode(url.Encode(line)).value
end
""", [(text, urllib.parse.quote(text, safe="") + " " + text) for text in (draw("az09 -._~%+/?&=#\u00e9\u20ac\U0001f600\"\\", 12) for _ in range(300))])
        cases = []
        for _ in range(500):
            query = draw(["a", "b", "=", "&", "+", "%20", "%C3%A9", "%2b", "\u00e9", "%3D", "%26"], 12)
            cases.append((query, repr(urllib.parse.parse_qsl(query, keep_blank_values=True))))
        self.compare("""
unit Row
    line: Text
    out Text
    var pairs = List[Text]()
    for p in url.ParseQuery(line)
        set pairs = append(pairs, "('" + p.name + "', '" + p.value + "')")
    end
    => "[" + joinText(pairs, ", ") + "]"
end
""", cases)
        cases = [(line, "invalid") for line in ("%", "%2", "%zz", "a%2", "%ff", "%C3", "%00", "%%20", "%+1")]
        for host in ("a.example", "127.0.0.1", "[::1]", "x"):
            for port in ("", ":", ":1", ":65535", ":0", ":65536", ":x", ":+1"):
                for rest in ("", "/", "?q", "/a/b?c=/d?e", "/a:b@c", "#f", "/a#b?c"):
                    url = f"http://{host}{port}{rest}"
                    target = (rest.split("#")[0] if rest.startswith("/") else "/" + rest.split("#")[0])
                    number = port[1:] or "80"
                    good = number.isdigit() and 0 < int(number) < 65536
                    cases.append((url, f"{host.strip('[]')} {number} {target}" if good else "invalid"))
        cases += [(line, "invalid") for line in ("", "http:/x", "ftp://x/", "http://", "http://:80/", "http://[::1", "http://[::1]x/", "http://a@b/")]
        self.compare("""
unit Row
    line: Text
    out Text
    let parsed = url.Parse(line)
    if parsed.ok
        => parsed.value.host + " " + toText(parsed.value.port) + " " + parsed.value.target
    else if url.Decode(line).ok and not text.StartsWith(line, "http") and not text.Contains(line, "/") and line != ""
        => "decoded"
    end
    => "invalid"
end
""", cases)


if __name__ == "__main__":
    unittest.main()
