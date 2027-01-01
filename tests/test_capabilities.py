"""Capabilities, external units and the libraries with effects, on both backends."""
import ctypes.util
import os
from pathlib import Path
import subprocess
import tempfile
import time
import unittest
import zlib

root = Path(__file__).resolve().parents[1]
nave = root / "build/nave"

SAY = """
unit Say
    text: Text
    uses console
    out Int
    from "libc.so.6" call int puts
end
"""


@unittest.skipUnless(nave.exists(), "build the compiler with make first")
class CapabilityTests(unittest.TestCase):
    def setUp(self):
        directory = tempfile.TemporaryDirectory()
        self.addCleanup(directory.cleanup)
        self.dir = Path(directory.name)
        (self.dir / "std").symlink_to(root / "std")

    def nave(self, *arguments, **options):
        return subprocess.run([nave, *map(str, arguments)], capture_output=True, text=True, cwd=self.dir, **options)

    def write(self, source):
        (self.dir / "main.nave").write_text(source)

    def run_both(self, source, *arguments, input="", reset=lambda: None, status=0, error=""):
        self.write(source)
        outputs = []
        for backend in ("native", "c"):
            reset()
            done = self.nave("run", "main.nave", "--backend", backend, *arguments, input=input)
            self.assertEqual((done.returncode, done.stderr), (status, error), backend)
            outputs.append(done.stdout)
        self.assertEqual(outputs[0], outputs[1])
        return outputs[0]

    def refuse(self, source, message):
        self.write(source)
        done = self.nave("check", "main.nave")
        self.assertEqual(done.returncode, 1, done.stdout)
        self.assertIn(message, done.stderr)

    def test_rules(self):
        main = "unit Main\n    {uses}out Int\n    {body}\nend\n"
        make = lambda uses, body: SAY + main.format(uses=uses and f"uses {uses}\n    ", body=body)
        self.refuse(make("", 'do Say("a")\n    => 1'), "Say uses console, so Main needs the line uses console before out")
        self.refuse(make("console, clock", 'do Say("a")\n    => 1'), "Main declares clock but calls nothing that uses it")
        self.refuse(make("console", '=> Say("a") + Say("b")'), "only one call in a statement may use a capability")
        self.refuse(make("console", "do 1 + 2\n    => 1"), "do needs a call that uses a capability")
        self.refuse(make("internet", "=> 1"), "unknown capability internet, expected console, files, network, clock or native")
        self.refuse(make("console, console", "=> 1"), "capability console is given twice")
        self.refuse(make("nothing", "=> 1"), "uses nothing is only for external units")
        self.refuse('import "std/fs.nave" as fs\nunit Main\n    uses files\n    out Int\n    do fs.Remove("x")\n    => 1\nend\n',
                    "do would ignore a possible failure, use do try to return it or let to check ok")

    def test_external_rules(self):
        unit = lambda line, out="Int", uses="uses nothing\n    ", first="x: Int": f"unit Main\n    {first}\n    {uses}out {out}\n    {line}\nend\n"
        self.refuse(unit('from "libc.so.6" call int labs', uses=""), "an external unit must state its effects")
        self.refuse(unit('from "nave" call launch'), "unknown runtime operation launch")
        self.refuse(unit('from "nave" call read_file', "Text", first="path: Text"), "read_file needs uses files")
        self.refuse(unit('from "../evil.so" call int f'), "expected a library file name such as libm.so.6")
        self.refuse(unit('from "libc.so.6" call int labs', first="x: List[Int]"), "external unit inputs must be Int, Decimal, Bool or Text")
        self.refuse(unit('from "libc.so.6" call int f', first="\n    ".join(f"x{i}: Int" for i in range(7))), "at most 8 Decimal and 6 other inputs")

    def test_allow(self):
        self.write(SAY + 'unit Main\n    uses console\n    out Int\n    do Say("seen")\n    => 1\nend\n')
        denied = self.nave("run", "main.nave", "--allow", "files,clock")
        self.assertEqual((denied.returncode, denied.stdout), (1, ""))
        self.assertIn("Main uses console, which --allow does not permit", denied.stderr)
        self.assertEqual(self.nave("run", "main.nave", "--allow", "console").stdout, "seen\n1\n")
        self.assertEqual(self.nave("build", "main.nave", "--allow", "clock", "-o", "out").returncode, 1)
        self.assertFalse((self.dir / "out").exists())

    def test_external_libraries(self):
        source = """
unit Labs
    x: Int
    uses nothing
    out Int
    from "libc.so.6" call long labs
end
unit Env
    name: Text
    uses native
    out Text
    from "libc.so.6" call text getenv
end
unit Mix
    a: Decimal
    b: Int
    uses nothing
    out Decimal
    from "libm.so.6" call double ldexp
end
unit Main
    name: Text
    uses native
    out Text
    let value = Env(name)
    => value + toText(Labs(-5)) + " " + toText(Mix(0.75, 4))
end
"""
        os.environ["NAVE_TEST"] = "héllo"
        self.assertEqual(self.run_both(source, "NAVE_TEST"), "héllo5 12\n")
        self.write(source)
        for backend in ("native", "c"):
            done = self.nave("run", "main.nave", "--backend", backend, "NAVE_ABSENT")
            self.assertEqual(done.returncode, 1, done.stdout)
            self.assertIn("external unit returned no text", done.stderr)

    @unittest.skipUnless(ctypes.util.find_library("z"), "zlib is not installed")
    def test_zlib(self):
        data = root / "README.md"
        for backend in ("native", "c"):
            done = self.nave("run", root / "examples/interop/zlib.nave", "--backend", backend, data)
            if backend == "c" and done.returncode and "libz" in done.stderr:
                continue
            self.assertEqual(done.stdout, f"{zlib.crc32(data.read_bytes())}\n", done.stderr)

    def test_console(self):
        source = """import "std/io.nave" as io
import "std/core.nave" as core
unit Count
    lines: Int
    uses console
    out Int
    let line = io.ReadLine()
    if not line.ok
        do io.WriteError(line.error)
        => lines
    end
    do io.WriteLine("<" + line.value + ">")
    => Count(lines + 1)
end
unit Main
    uses console
    out Int
    => Count(0)
end
"""
        out = self.run_both(source, input="one\n\nlast é", error="end of input\n")
        self.assertEqual(out, "<one>\n<>\n<last é>\n3\n")
        many = self.run_both(source, input="x\n" * 50000, error="end of input\n")
        self.assertEqual(many, "<x>\n" * 50000 + "50000\n")
        everything = """import "std/io.nave" as io
unit Main
    uses console
    out Text
    let all = io.ReadAll()
    if all.ok
        => toText(size(all.value))
    end
    => all.error
end
"""
        self.assertEqual(self.run_both(everything, input="a\nb\n" * 30000), "120000\n")

    def test_streams(self):
        source = """import "std/io.nave" as io
unit Main
    path: Text
    uses files
    out List[Text]
    let target = io.OpenWrite(path)
    let a = io.Send(target.value, "one\\ntwo")
    let b = io.Close(target.value)
    let more = io.OpenAppend(path)
    let c = io.Send(more.value, "!\\n")
    let d = io.Close(more.value)
    let file = io.OpenRead(path)
    let first = io.NextLine(file.value)
    let second = io.NextLine(file.value)
    let third = io.NextLine(file.value)
    let closed = io.Close(file.value)
    let again = io.Close(file.value)
    let late = io.NextLine(file.value)
    let missing = io.OpenRead("none/x")
    => [toText(a.ok and b.ok and c.ok and d.ok and closed.ok), first.value, second.value, third.error, toText(again.ok), toText(late.ok), missing.error]
end
"""
        out = self.run_both(source, "s.txt")
        self.assertEqual(out, "[true, one, two!, end of input, false, false, none/x: No such file or directory]\n")
        self.assertEqual((self.dir / "s.txt").read_text(), "one\ntwo!\n")

    def test_files(self):
        source = """import "std/fs.nave" as fs
unit Main
    uses files
    out List[Text]
    let made = fs.MakeDirectory("d")
    let twice = fs.MakeDirectory("d")
    let written = fs.Write("d/a.txt", "é\\n")
    let added = fs.Append("d/a.txt", "x")
    let read = fs.Read("d/a.txt")
    let length = fs.Size("d/a.txt")
    let bytes = fs.WriteBytes("d/b", [0, 255, 10])
    let raw = fs.ReadBytes("d/b")
    let bad = fs.Read("d/b")
    let copied = fs.Copy("d/a.txt", "d/c")
    let blocked = fs.Copy("d/a.txt", "d/b")
    let moved = fs.Rename("d/c", "d/Z")
    let clash = fs.Rename("d/Z", "d/b")
    let names = fs.ListNames("d")
    let full = fs.Remove("d")
    let gone = fs.Remove("d/Z")
    let left = fs.Exists("d/Z")
    let folder = fs.IsDirectory("d")
    let file = fs.IsFile("d")
    => [toText(made.ok), twice.error, toText(written.value), toText(added.value), read.value, toText(length.value), toText(bytes.value), toText(size(raw.value)) + toText(raw.value[1]), bad.error, toText(copied.ok), blocked.error, moved.value, clash.error, joinText(names.value, ","), full.error, toText(gone.ok), toText(left), toText(folder), toText(file)]
end
"""
        import shutil
        out = self.run_both(source, reset=lambda: shutil.rmtree(self.dir / "d", ignore_errors=True))
        self.assertEqual(out.strip("[]\n").split(", "), [
            "true", "d: File exists", "3", "1", "é\nx", "4", "3", "3255", "d/b: contains a null byte",
            "true", "d/a.txt to d/b: destination already exists", "d/Z", "d/Z to d/b: destination already exists", "Z,a.txt,b", "d: Directory not empty",
            "true", "false", "true", "false"])
        self.assertEqual((self.dir / "d/b").read_bytes(), b"\0\xff\n")

    def test_paths(self):
        source = """import "std/fs.nave" as fs
unit Main
    a: Text
    b: Text
    out List[Text]
    => [fs.JoinPath(a, b), fs.FileName(a), fs.Parent(a), fs.Extension(a)]
end
"""
        for a, b in [("x/y.tar.gz", "z"), ("/x", "/z"), ("x/", "z"), ("", "z"), (".hidden", "a/b"), ("/a/b", ""), ("é/ü.ñ", "z")]:
            name = os.path.basename(a)
            expected = [os.path.join(a, b), name, os.path.dirname(a), os.path.splitext(name)[1]]
            self.assertEqual(self.run_both(source, a, b), f"[{', '.join(expected)}]\n")

    def test_clock(self):
        source = """import "std/time.nave" as time
unit Main
    uses clock
    out List[Int]
    let now = time.Now()
    let start = time.Steady()
    do time.Sleep(30)
    let stop = time.Steady()
    => [now, stop - start]
end
"""
        self.write(source)
        for backend in ("native", "c"):
            before = time.time() * 1000
            done = self.nave("run", "main.nave", "--backend", backend)
            now, waited = map(int, done.stdout.strip("[]\n").split(", "))
            self.assertTrue(before - 1 <= now <= time.time() * 1000, done.stdout)
            self.assertGreaterEqual(waited, 30)
            self.assertLess(waited, 3_000_000_000)


if __name__ == "__main__":
    unittest.main()
