"""Measure v0.5 library workloads and selected context size. Uses Nave, Python and cc."""
import json
from pathlib import Path
import platform
import statistics
import subprocess
import sys
import tempfile
import time

root = Path(__file__).resolve().parents[1]
nave = root / "build/nave"
imports = "".join(f'import "{name}.nave" as {name}\n' for name in ("text", "collections"))
build_text = """unit Build
    n: Int
    t: {type}
    out Int
    if n == 0
        => size({result})
    else
        => Build(n - 1, {step})
    end
end
unit Main
    out Int
    => Build(20000, {start})
end
"""
workloads = {
    "text with + (20k)": (
        build_text.format(type="Text", result="t", step='t + "x"', start='""'),
        "t = ''\nfor _ in range(20000): t = t + 'x'\nprint(len(t))"),
    "text with append and joinText (20k)": (
        build_text.format(type="List[Text]", result='joinText(t, "")',
                          step='append(t, "x")', start="List[Text]()"),
        "t = []\nfor _ in range(20000): t.append('x')\nprint(len(''.join(t)))"),
    "RangeInt and SumInt (1M)": (
        "unit Main\n    out Int\n"
        "    => collections.SumInt(collections.RangeInt(0, 1000000))\nend\n",
        "print(sum(list(range(1000000))))"),
    "SortInt (200k)": (
        "unit Main\n    out Int\n    var values = List[Int]()\n"
        "    for x in collections.RangeInt(0, 200000)\n"
        "        set values = append(values, x * 7919 % 200003)\n    end\n"
        "    => collections.SortInt(values)[1000]\nend\n",
        "print(sorted([x * 7919 % 200003 for x in range(200000)])[1000])"),
    "Repeat and Replace (100k matches)": (
        'unit Main\n    out Int\n'
        '    => size(text.Replace(text.Repeat("ab,", 100000), ",", "--"))\nend\n',
        "print(len(('ab,' * 100000).replace(',', '--')))"),
}


def measure(command, expected):
    samples = []
    for _ in range(9):
        start = time.perf_counter_ns()
        output = subprocess.check_output(list(map(str, command)), text=True)
        samples.append((time.perf_counter_ns() - start) / 1e6)
        assert output == expected, (command, output, expected)
    return round(statistics.median(samples), 2)


with tempfile.TemporaryDirectory() as directory:
    folder = Path(directory)
    for library in (root / "std").glob("*.nave"):
        (folder / library.name).write_text(library.read_text())
    main, script = folder / "main.nave", folder / "main.py"
    results = {}
    for name, (source, python) in workloads.items():
        main.write_text(imports + source)
        script.write_text(python)
        expected = subprocess.check_output([sys.executable, str(script)], text=True)
        results[name] = {"python": measure([sys.executable, script], expected)}
        for backend in ("native", "c"):
            app = folder / backend
            subprocess.run([str(nave), "build", str(main), "--backend", backend,
                            "-o", str(app)], check=True)
            results[name][backend] = measure([app], expected)
    # The last program uses two library units. Compare its context with all sources.
    selected = subprocess.check_output(
        [str(nave), "context", str(main), "--unit", "Main", "--deps", "--source", "--compact"])
    full = sum(len(path.read_bytes()) for path in folder.glob("*.nave"))
    print(json.dumps({"platform": platform.platform(), "repeats": 9,
                      "runtime_ms_median": results,
                      "context_utf8_bytes": {"full": full, "selected": len(selected)}}, indent=2))
