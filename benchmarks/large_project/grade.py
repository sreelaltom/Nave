"""Grade a changed copy of the large program.

python3 benchmarks/large_project/grade.py nave|python DIRECTORY [--base] prints one JSON object.
The expected answers come from the reference solution in Python, or with --base from the unchanged program.
"""
from concurrent.futures import ThreadPoolExecutor
import json
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

here = Path(__file__).resolve().parent
sys.path.insert(0, str(here))
from data import FILES, make
from generate import generate, modules

ARGUMENTS = {"sales0": "20000", "sales1": "Graz", "sales2": "2026-06-01", "carriers0": "2026-05-01", "carriers1": "Austria",
             "categories0": "2", "categories1": "2026-08-15", "suppliers0": "Graz", "months0": "trade", "months1": "Austria",
             "segments0": "2026-07-01", "places0": "tools", "campaigns0": "1000", "campaigns1": "30", "audits0": "1100", "exports0": "7"}
# Runs all cases in one process, so that grading Python does not take longer than Nave.
BATCH = """
import json, sys
sys.path.insert(0, sys.argv[1])
import main
answers = []
for path, command, argument in json.load(sys.stdin):
    try:
        answers.append(main.main(path, command, argument))
    except Exception as error:
        answers.append(f"stopped: {type(error).__name__}: {error}")
json.dump(answers, sys.stdout)
"""


def cases(directory, base):
    """Group, data file, command and argument of each check."""
    commands = [(group, f"{group}-{name}", ["", ARGUMENTS[template]]) for group, name, template, _ in modules()]
    for group, command, arguments in commands:
        for argument in arguments:
            special = command in ("carriers-nordpost", "audits-unpaid")
            if base or not special:
                yield "unchanged", "plain", command, argument
            if base:
                continue
            if command == "carriers-nordpost":
                yield "surcharge", "plain", command, argument
                yield "surcharge", "reserved", command, argument
                continue
            if command == "audits-unpaid":
                yield "unpaid", "plain", command, argument
                yield "unpaid", "reserved", command, argument
            yield "discounts", "discounts", command, argument
            yield "returned", "returned", command, argument
            if group in ("suppliers", "places", "exports"):
                yield "reserved", "reserved", command, argument
    for command in ("sales-mars", "moon", "nothing-here"):
        yield "unchanged", "plain", command, ""
    if not base:
        for name in ("plain", "discounts", "returned"):
            for argument in ("", "3", "100"):
                yield "top", name, "top-customers", argument


def run_python(directory, checks):
    done = subprocess.run([sys.executable, "-B", "-c", BATCH, str(directory)], input=json.dumps(checks), capture_output=True, text=True, timeout=300)
    if done.returncode:
        return None, done.stderr.strip().splitlines()[-1:]
    return json.loads(done.stdout), []


def run_nave(directory, checks, temporary):
    nave = here.parents[1] / "build/nave"
    program = Path(temporary) / "program"
    shutil.copytree(directory, program, ignore=shutil.ignore_patterns("std"))
    shutil.copytree(here.parents[1] / "std", program / "std")
    built = subprocess.run([str(nave), "build", str(program / "main.nave"), "-o", str(program / "main")], capture_output=True, text=True)
    if built.returncode:
        return None, built.stderr.strip().splitlines()[:5]

    def one(case):
        done = subprocess.run([str(program / "main"), *case], capture_output=True, text=True, timeout=60)
        return done.stdout.removesuffix("\n") if not done.returncode else "stopped: " + done.stderr.strip()
    with ThreadPoolExecutor(8) as pool:
        return list(pool.map(one, checks)), []


def takes_day(language, directory):
    """Whether the price of a line needs the day as its third input, without a default."""
    if language == "nave":
        found = re.search(r"unit LineTotal\n((?:    \w+: .*\n)+)", (directory / "core/pricing.nave").read_text())
        names = re.findall(r"(\w+): ([\w.]+)", found[1]) if found else []
    else:
        found = re.search(r"def line_total\(([^)]*)\)", (directory / "core/pricing.py").read_text())
        names = re.findall(r"(\w+): ([\w. =|]+)", found[1]) if found else []
    return len(names) == 3 and names[2] in (("day", "Int"), ("day", "int"))


def grade(language, directory, base=False):
    with tempfile.TemporaryDirectory() as temporary:
        reference = Path(temporary) / "reference"
        generate("python", reference, not base)
        files = {}
        for name, options in FILES.items():
            files[name] = Path(temporary) / f"{name}.json"
            files[name].write_text(json.dumps(make(**options)))
        plan = list(cases(directory, base))
        checks = [[str(files[name]), command, argument] for _, name, command, argument in plan]
        expected, problem = run_python(reference, checks)
        assert expected is not None, problem
        assert not any(answer.startswith("stopped") for answer in expected), [answer for answer in expected if answer.startswith("stopped")][:3]
        answers, problem = run_python(directory, checks) if language == "python" else run_nave(directory, checks, temporary)
    groups, failed = {}, []
    for i, (group, name, command, argument) in enumerate(plan):
        ok = answers is not None and answers[i] == expected[i]
        passed, total = groups.get(group, (0, 0))
        groups[group] = (passed + ok, total + 1)
        if not ok:
            failed.append(f"{group}: {command} '{argument}'")
    if not base:
        groups["input"] = (int(takes_day(language, Path(directory))), 1)
    return {"runs": answers is not None, "problem": problem, "passed": sum(one for one, _ in groups.values()),
            "checks": sum(total for _, total in groups.values()),
            "changes_complete": sorted(group for group, (one, total) in groups.items() if one == total),
            "groups": {group: f"{one}/{total}" for group, (one, total) in groups.items()},
            "failed": failed[:12], "failed_commands": len({item.split(" ")[1] for item in failed})}


if __name__ == "__main__":
    print(json.dumps(grade(sys.argv[1], Path(sys.argv[2]).resolve(), "--base" in sys.argv), indent=2))
