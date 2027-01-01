"""Grade programs an AI wrote from docs/ai-guide.md and docs/ai-libraries.md.

Pass a directory of t1.nave to t6.nave, or nothing for the recorded trial.
"""
import json
from pathlib import Path
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
nave = root / "build/nave"
programs = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else Path(__file__).with_name("library_trial")
orders = {"orders": [{"customer": "Bo \"B\"", "amount": "0.10"}, {"customer": "Ann", "amount": "12.50"},
                     {"customer": "Bo \"B\"", "amount": "0.20"}]}
# Files before, arguments, standard input, expected output and files afterwards.
cases = {
    "t1": [({"f": "one two\n\nthree  four\n"}, ["f"], "", "3 lines, 4 words", {}), ({"f": ""}, ["f"], "", "0 lines, 0 words", {}),
           ({"f": "no end"}, ["f"], "", "0 lines, 2 words", {}), ({}, ["gone"], "", "cannot read gone", {})],
    "t2": [({"s": json.dumps(orders)}, ["s", "t"], "", "2", {"t": '{"Bo \\"B\\"":"0.30","Ann":"12.50"}'}),
           ({"s": '{"orders": []}'}, ["s", "t"], "", "0", {"t": "{}"}),
           ({"s": "{"}, ["s", "t"], "", "bad input", {"t": None}), ({}, ["s", "t"], "", "bad input", {"t": None})],
    "t3": [({}, [], "first\n\nsecond\nlast", "1: first\n2: second\n3: last\n3 lines", {}), ({}, [], "", "0 lines", {}),
           ({}, [], "x\n" * 20000, "".join(f"{i}: x\n" for i in range(1, 20001)) + "20000 lines", {})],
    "t4": [({}, ["2027-01-02", "2026-12-30"], "", "-3 3", {}), ({}, ["2024-02-28", "2024-03-01"], "", "2 5", {}),
           ({}, ["2027-02-30", "2027-01-01"], "", "bad date", {}), ({}, ["2027-01-01", "soon"], "", "bad date", {})],
    "t5": [({"d/b.txt": "b", "d/a.txt": "é", "d/c.md": "c", "d/Z.txt": "", "d/sub.txt/x": "x"}, ["d", "out"], "", "Z.txt,a.txt,b.txt",
            {"out/a.txt": "é", "out/b.txt": "b", "out/Z.txt": "", "out/c.md": None, "out/sub.txt": None}),
           ({}, ["none", "out"], "", "failed", {}), ({"d/a.txt": "a", "out/x": ""}, ["d", "out"], "", "failed", {})],
    "t6": [({}, ["10.00", "3"], "", "3.34 3.33 3.33", {}), ({}, ["0.05", "2"], "", "0.03 0.02", {}), ({}, ["0.00", "2"], "", "0.00 0.00", {}),
           ({}, ["1.00", "1"], "", "1.00", {}), ({}, ["1.0", "1"], "", "bad amount", {}), ({}, ["-1.00", "1"], "", "bad amount", {}),
           ({}, ["1.00", "0"], "", "bad amount", {}), ({}, ["x", "1"], "", "bad amount", {})],
}


def grade(name):
    for backend in ("native", "c"):
        with tempfile.TemporaryDirectory() as directory:
            app = Path(directory) / "app"
            (Path(directory) / "a/b").mkdir(parents=True)
            (Path(directory) / "std").symlink_to(root / "std")
            source = Path(directory) / "a/b" / f"{name}.nave"
            source.write_text((programs / f"{name}.nave").read_text())
            build = subprocess.run([nave, "build", source, "--backend", backend, "-o", app], capture_output=True, text=True)
            if build.returncode:
                return build.stderr.replace(directory + "/a/b/", "")
            for number, (before, arguments, given, expected, after) in enumerate(cases[name]):
                place = Path(directory) / str(number)
                place.mkdir()
                for path, content in before.items():
                    (place / path).parent.mkdir(parents=True, exist_ok=True)
                    (place / path).write_text(content)
                done = subprocess.run([app, *arguments], input=given, capture_output=True, text=True, cwd=place, timeout=20)
                if done.stdout != expected + "\n":
                    return f"{backend} case {number}: {done.stdout[:200]!r} {done.stderr[:200]}"
                for path, content in after.items():
                    found = (place / path).read_text() if (place / path).is_file() else None
                    if found != content:
                        return f"{backend} case {number}: {path} holds {found!r}"
    return None


results = [{"program": name, "passed": not (problem := grade(name)), **({"problem": problem} if problem else {})} for name in cases]
size = lambda name: len((root / "docs" / name).read_bytes())
print(json.dumps({"passed": sum(item["passed"] for item in results), "total": len(results), "programs": results,
                  "utf8_bytes": {"ai_guide": size("ai-guide.md"), "ai_libraries": size("ai-libraries.md")}}, indent=2))
