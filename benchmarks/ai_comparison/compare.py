"""Shared pieces of the Nave and Python editing comparison.

compare.py prompts DIRECTORY        write one prompt per setup
compare.py grade LANGUAGE ANSWERS   grade t1.txt to t12.txt
compare.py sizes                    measure the context each task needs
"""
import ast
import json
from pathlib import Path
import re
import shutil
import statistics
import subprocess
import sys
import tempfile

here = Path(__file__).resolve().parent
root = here.parents[1]
nave = str(root / "build/nave")
tasks = json.loads((here / "tasks.json").read_text())
suffix = {"nave": ".nave", "python": ".py"}
fence = "`" * 3


def snake(name):
    return re.sub(r"(?<=[a-z])(?=[A-Z])", "_", name).lower()


def python_name(name):
    module, item = name.split(".")
    return f"{module}.{item if item in ('Line', 'Order', 'Product') else snake(item)}"


def wording(task, language):
    convert = python_name if language == "python" else str
    return re.sub(r"\{([\w.]+)\}", lambda m: convert(m[1]), task["text"])


# ---------------------------------------------------------------- answers

def sections(answer):
    """Split an answer into {module: text}. Lines such as '@@ orders' start a module."""
    result, module = {}, None
    for line in answer.splitlines():
        header = re.match(r"@@\s*(\w+)(?:\.\w+)?\s*$", line.strip())
        if header:
            module = header[1]
            result.setdefault(module, [])
        elif module and not line.startswith(fence):
            result[module].append(line)
    return {name: "\n".join(lines) + "\n" for name, lines in result.items()}


def nave_parts(source):
    """Return imports and [(name, first line, end line)] of declarations with comments."""
    lines, imports, parts = source.splitlines(), [], []
    i = comment = 0
    comment = None
    while i < len(lines):
        text = lines[i].strip()
        match = re.match(r"(?:export\s+)?(?:unit|record)\s+(\w+)$", text)
        if match:
            start, depth = i if comment is None else comment, 1
            while depth:
                i += 1
                if i >= len(lines):
                    raise SyntaxError("missing end")
                word = lines[i].split("#")[0].split()
                depth += bool(word) and word[0] in ("if", "for")
                depth -= word == ["end"]
            parts.append((match[1], start, i + 1))
            comment = None
        elif text.startswith("import "):
            imports.append(text)
            comment = None
        elif text.startswith("#"):
            comment = i if comment is None else comment
        else:
            comment = None
        i += 1
    return imports, parts


def python_parts(source):
    lines, imports, parts = source.splitlines(), [], []
    for node in ast.parse(source).body:
        if isinstance(node, (ast.Import, ast.ImportFrom)):
            imports.append("\n".join(lines[node.lineno - 1:node.end_lineno]))
        elif isinstance(node, (ast.FunctionDef, ast.ClassDef)):
            start = min([node.lineno] + [d.lineno for d in node.decorator_list]) - 1
            while start and lines[start - 1].startswith("#"):
                start -= 1
            parts.append((node.name, start, node.end_lineno))
    return imports, parts


def splice(original, edit, language):
    """Replace declarations by name. Add new imports and declarations."""
    split = nave_parts if language == "nave" else python_parts
    lines, edits = original.splitlines(), edit.splitlines()
    imports, parts = split(original)
    new_imports, new_parts = split(edit)
    known = {name: (start, end) for name, start, end in parts}
    added = []
    for name, start, end in sorted(new_parts, key=lambda p: -known.get(p[0], (0, 0))[0]):
        if name in known:
            a, b = known[name]
            lines[a:b] = edits[start:end]
        else:
            added += [""] + edits[start:end]
    extra = [item for item in new_imports if item not in imports]
    return "\n".join(extra + lines + added) + "\n"


# ---------------------------------------------------------------- grading

def test_program(task, language):
    if language == "nave":
        body = "\n".join(f"    set r = append(r, toText({t}))" for t in task["tests"])
        return f'''import "catalog.nave" as catalog
import "money.nave" as money
import "orders.nave" as orders
import "report.nave" as report
unit P
    out List[catalog.Product]
    => catalog.Products()
end
unit N
    out List[orders.Order]
    => List[orders.Order]()
end
unit O
    customer: Text
    lines: Text
    coupon: Text
    out orders.Order
    => orders.Order(7, customer, orders.ParseLines(lines), coupon)
end
unit L
    values: List[Int]
    out Text
    var r = List[Text]()
    for v in values
        set r = append(r, toText(v))
    end
    => joinText(r, ",")
end
unit Main
    out Text
    var r = List[Text]()
{body}
    => joinText(r, "\\n~\\n")
end
'''
    names = r"\b(catalog|money|orders|report)\.\w+"
    body = "\n".join("r.append(str(" + re.sub(names, lambda m: python_name(m[0]), t) + "))" for t in task["tests"])
    return f'''import catalog, money, orders, report
P = catalog.products
N = list
O = lambda customer, lines, coupon: orders.Order(7, customer, orders.parse_lines(lines), coupon)
L = lambda values: ",".join(map(str, values))
r = []
{body}
print("\\n~\\n".join(r).replace("True", "true").replace("False", "false"))
'''


def attempt(task, answer, language):
    """Return (stage, outputs or message). Stages: edit, check, run, done."""
    with tempfile.TemporaryDirectory() as directory:
        folder = Path(directory)
        shutil.copytree(here / language, folder, dirs_exist_ok=True)
        if language == "nave":
            shutil.copytree(root / "std", folder / "std")
        try:
            edits = sections(answer)
            if not edits:
                return "edit", "no sections"
            for module, edit in edits.items():
                path = folder / (module + suffix[language])
                path.write_text(splice(path.read_text(), edit, language))
        except (SyntaxError, OSError) as error:
            return "edit", str(error)
        test = folder / ("test_it" + suffix[language])
        test.write_text(test_program(task, language))
        if language == "nave":
            for entry in ("main.nave", "test_it.nave"):
                check = subprocess.run([nave, "check", str(folder / entry)], capture_output=True, text=True)
                if check.returncode:
                    return "check", check.stderr.replace(directory + "/", "").strip()
            command = [nave, "run", str(test), "--backend", "native"]
        else:
            command = [sys.executable, str(test)]
        try:
            run = subprocess.run(command, capture_output=True, text=True, timeout=20)
        except subprocess.TimeoutExpired:
            return "run", "timeout"
        if run.returncode:
            return "run", run.stderr.strip()[-300:]
        return "done", run.stdout[:-1].split("\n~\n")


def grade(language, answers):
    rows = []
    for task in tasks:
        path = Path(answers) / (task["id"] + ".txt")
        stage, result = attempt(task, path.read_text(), language) if path.exists() else ("edit", "no answer")
        row = {"task": task["id"], "passed": stage == "done" and result == task["expected"]}
        if not row["passed"]:
            row["stage"] = "wrong output" if stage == "done" else stage
            row["detail"] = ([[a, b] for a, b in zip(result, task["expected"]) if a != b][:2]
                             if stage == "done" else result)
        rows.append(row)
    return rows


# ---------------------------------------------------------------- context

def python_edit_context(name):
    """The same content as nave context --edit, produced for the Python project."""
    sources = {m: (here / "python" / (m + ".py")).read_text() for m in ("money", "catalog", "orders", "report", "main")}
    trees = {m: ast.parse(text) for m, text in sources.items()}
    module, item = name.split(".")
    lines = {m: text.splitlines() for m, text in sources.items()}
    found = {(m, n.name): n for m, t in trees.items() for n in t.body if isinstance(n, (ast.FunctionDef, ast.ClassDef))}
    span = {(m, p[0]): p[1:] for m in sources for p in python_parts(sources[m])[1]}

    def references(m, node):
        result = []
        for child in ast.walk(node):
            key = None
            if isinstance(child, ast.Name):
                key = (m, child.id)
            elif isinstance(child, ast.Attribute) and isinstance(child.value, ast.Name):
                key = (child.value.id, child.attr)
            if key in found and key not in result:
                result.append(key)
        return result

    def local(key):
        return key[1] if key[0] == module else ".".join(key)

    target = (module, item)
    uses = [k for k in references(module, found[target]) if k != target]
    functions = [k for k in uses if isinstance(found[k], ast.FunctionDef)]
    types = [k for k in uses if isinstance(found[k], ast.ClassDef)]
    for key in functions + types:
        pass
    queue = functions + types
    while queue:
        key = queue.pop(0)
        node = found[key]
        part = node.args if isinstance(node, ast.FunctionDef) else node
        for other in references(key[0], part) + (references(key[0], node.returns) if isinstance(node, ast.FunctionDef) and node.returns else []):
            if isinstance(found[other], ast.ClassDef) and other not in types:
                types.append(other)
                queue.append(other)
    a, b = span[target]
    out = [f"# edit {module}.py:{found[target].lineno}"]
    out += [i for i in python_parts(sources[module])[0]] + lines[module][a:b]
    if functions:
        out += ["", "# uses"]
    for key in functions:
        start = span[key][0]
        out += lines[key[0]][start:found[key].lineno - 1]
        out.append(lines[key[0]][found[key].lineno - 1].replace("def " + key[1], "def " + local(key)))
    if types:
        out += ["", "# types"]
    for key in types:
        a, b = span[key]
        out += [line.replace("class " + key[1], "class " + local(key)) for line in lines[key[0]][a:b]]
    callers = []
    for (m, caller), node in found.items():
        if (m, caller) == target or not isinstance(node, ast.FunctionDef):
            continue
        rows = sorted({c.lineno for c in ast.walk(node)
                       if (isinstance(c, ast.Name) and (m, c.id) == target)
                       or (isinstance(c, ast.Attribute) and isinstance(c.value, ast.Name) and (c.value.id, c.attr) == target)})
        callers += [f"{m}.py:{row} {caller}: {lines[m][row - 1].strip()}" for row in rows]
    if callers:
        out += ["", "# callers"] + callers
    return "\n".join(out) + "\n"


def edit_contexts(language):
    if language == "python":
        return lambda name: python_edit_context(python_name(name))

    def show(name):
        module, item = name.split(".")
        with tempfile.TemporaryDirectory() as directory:
            shutil.copytree(here / "nave", directory, dirs_exist_ok=True)
            shutil.copytree(root / "std", Path(directory) / "std")
            return subprocess.check_output([nave, "context", directory + "/main.nave", "--unit",
                                            f"{module}.nave::{item}", "--edit"], text=True)
    return show


def files(language, modules=("money", "catalog", "orders", "report", "main")):
    return "\n".join(f"File {m}{suffix[language]}\n{fence}\n{(here / language / (m + suffix[language])).read_text()}{fence}\n"
                     for m in modules)


def prompts(directory):
    examples = {"nave": "@@ orders\n# Shipping is free from 40.00 up.\nexport unit Shipping\n    amount: Int\n    out Int\n    => 0\nend",
                "python": "@@ orders\n# Shipping is free from 40.00 up.\ndef shipping(amount: int) -> int:\n    return 0"}
    for setup, language in (("nave-edit", "nave"), ("python-files", "python"), ("python-edit", "python")):
        unit = "unit or record" if language == "nave" else "function or class"
        out = [f"# {len(tasks)} editing tasks in {language.capitalize()}\n",
               f"The project is a small shop with the files money, catalog, orders, report and main. The tasks are independent: each one starts from the original project, not from your earlier answers. Money is in whole cents.\n",
               f"For task N, write a file tN.txt. It contains only what changes: each changed or new {unit} in full, under a line that names its module. Everything you leave out stays as it is. New imports may go first in a section. Example:\n",
               f"{fence}\n{examples[language]}\n{fence}\n"]
        if setup == "nave-edit":
            out += ["Nave is a new language. This guide describes it. In this project the library is imported as \"std/text.nave\" and so on.\n",
                    "----- guide -----\n", (root / "docs/ai-guide.md").read_text(), "----- end of guide -----\n"]
        if setup == "python-files":
            out += ["Use Python 3.12 or later and only the standard library.\n", files("python")]
        else:
            if language == "python":
                out += ["Use Python 3.12 or later and only the standard library.\n"]
            out += [f"Each task shows the {unit.split()[0]}s to change with the contracts they use and the lines that call them. For a new {unit.split()[0]}, it shows a neighbour from the same file.\n"]
        show = edit_contexts(language)
        for task in tasks:
            out.append(f"## {task['id']}\n\n{wording(task, language)}\n")
            if setup != "python-files":
                out += [f"{fence}\n{show(name)}{fence}\n" for name in task["context"]]
        Path(directory, setup + ".md").write_text("\n".join(out))


def sizes():
    """Bytes a model must read for one task on its own, and the reference answers."""
    size = lambda text: len(text.encode())
    result = {"guide": size((root / "docs/ai-guide.md").read_text()), "tasks": {}}
    for task in tasks:
        modules = sorted({name.split(".")[0] for name in task["context"]})
        row = {}
        for language in ("nave", "python"):
            show = edit_contexts(language)
            row[language + "_edit"] = sum(size(show(name)) for name in task["context"])
            row[language + "_changed_files"] = sum(size((here / language / (m + suffix[language])).read_text()) for m in modules)
            row[language + "_reference_answer"] = size((here / "reference" / language / (task["id"] + ".txt")).read_text())
        result["tasks"][task["id"]] = row
    keys = list(next(iter(result["tasks"].values())))
    result["median"] = {k: statistics.median(r[k] for r in result["tasks"].values()) for k in keys}
    result["whole_project"] = {l: sum(size(p.read_text()) for p in (here / l).glob("*" + suffix[l])) for l in suffix}
    return result


if __name__ == "__main__":
    if sys.argv[1:2] == ["prompts"]:
        prompts(sys.argv[2])
    elif sys.argv[1:2] == ["grade"]:
        rows = grade(sys.argv[2], sys.argv[3])
        print(json.dumps({"passed": sum(r["passed"] for r in rows), "total": len(rows), "tasks": rows}, indent=2, ensure_ascii=False))
    elif sys.argv[1:2] == ["sizes"]:
        print(json.dumps(sizes(), indent=2))
    else:
        raise SystemExit(__doc__)
