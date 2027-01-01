"""Grade programs an AI wrote from docs/ai-guide.md, and measure the guide's size.

Pass a directory of t1.nave to t8.nave, or nothing for the recorded trial.
"""
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
nave = str(root / "build/nave")
recorded = Path(__file__).with_name("guide_trial")
programs = Path(sys.argv[1]) if len(sys.argv) > 1 else recorded
results = []
with tempfile.TemporaryDirectory() as directory:
    folder = Path(directory)
    shutil.copytree(root / "std", folder / "std")
    for task in json.loads((recorded / "tasks.json").read_text()):
        source = folder / (task["program"] + ".nave")
        shutil.copy(programs / source.name, source)
        passed = True
        for backend in ("native", "c"):
            app = folder / "app"
            build = subprocess.run([nave, "build", str(source), "--backend", backend, "-o", str(app)],
                                   capture_output=True)
            passed = passed and not build.returncode
            for case in task["cases"] if passed else []:
                run = subprocess.run([str(app), *case["args"]], capture_output=True, text=True, timeout=20)
                passed = passed and run.stdout == case["expected"] + "\n"
        results.append({"program": task["program"], "passed": passed})
size = lambda name: len((root / "docs" / name).read_bytes())
print(json.dumps({"passed": sum(item["passed"] for item in results), "total": len(results),
                  "programs": results, "utf8_bytes": {
                      "ai_guide": size("ai-guide.md"),
                      "language_grammar_and_library_docs": size("language.md") + size("grammar.md")
                      + size("standard-library.md")}}, indent=2))
