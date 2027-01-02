"""Compare what the same mistakes print in Nave, C (GCC) and Python."""
import json
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
NAVE = ROOT / "build" / "nave"

# Each program is right, and one line is replaced by a wrong one.
RIGHT = {
    "nave": '''record Item
    name: Text
    price: Int
end

unit Total
    items: List[Item]
    factor: Int
    out Int
    var total = 0
    for item in items
        set total = total + item.price * factor
    end
    => total
end

unit Main
    out Text
    let items = [Item("pen", 3), Item("book", 9)]
    => "total " + toText(Total(items, 2))
end
''',
    "c": '''#include <stdio.h>

typedef struct {
    const char *name;
    int price;
} Item;

static int total_of(const Item *items, int count, int factor) {
    int total = 0;
    for (int i = 0; i < count; ++i) {
        total = total + items[i].price * factor;
    }
    return total;
}

int main(void) {
    Item items[] = {{"pen", 3}, {"book", 9}};
    printf("total %d\\n", total_of(items, 2, 2));
}
''',
    "python": '''from dataclasses import dataclass


@dataclass
class Item:
    name: str
    price: int


def total_of(items: list[Item], factor: int) -> int:
    total = 0
    for item in items:
        total = total + item.price * factor
    return total


def main() -> str:
    items = [Item("pen", 3), Item("book", 9)]
    return "total " + str(total_of(items, 2))


print(main())
''',
}
MISTAKES = {
    "Misspelled field": {
        "nave": ("item.price * factor", "item.prise * factor"),
        "c": ("items[i].price * factor", "items[i].prise * factor"),
        "python": ("item.price * factor", "item.prise * factor")},
    "Misspelled name": {
        "nave": ("=> total\n", "=> totl\n"),
        "c": ("return total;", "return totl;"),
        "python": ("return total\n", "return totl\n")},
    "Missing argument": {
        "nave": ("Total(items, 2)", "Total(items)"),
        "c": ("total_of(items, 2, 2)", "total_of(items, 2)"),
        "python": ("total_of(items, 2)", "total_of(items)")},
    "Text for a number": {
        "nave": ('Item("book", 9)', 'Item("book", "9")'),
        "c": ('{"book", 9}', '{"book", "9"}'),
        "python": ('Item("book", 9)', 'Item("book", "9")')},
    "Number joined to a text": {
        "nave": ("toText(Total(items, 2))", "Total(items, 2)"),
        "python": ("str(total_of(items, 2))", "total_of(items, 2)")},
    "Changed a fixed value": {
        "nave": ("var total = 0", "let total = 0"),
        "c": ("int total = 0", "const int total = 0")},
}
COMMANDS = {
    "nave": ("main.nave", [str(NAVE), "check", "main.nave"]),
    "c": ("main.c", ["gcc", "-std=c17", "-Wall", "-fsyntax-only", "main.c"]),
    "python": ("main.py", [sys.executable, "main.py"]),
}


def compact(text):
    return "".join(text.split())


def main():
    results = {}
    with tempfile.TemporaryDirectory() as folder:
        for title, languages in {"No mistake": dict.fromkeys(RIGHT, ("", "")), **MISTAKES}.items():
            row = results[title] = {}
            for language, (right, wrong) in languages.items():
                name, command = COMMANDS[language]
                source = RIGHT[language]
                assert not right or source.count(right) == 1, (title, language)
                changed = source.replace(right, wrong) if right else source
                (Path(folder) / name).write_text(changed)
                run = subprocess.run(command, cwd=folder, capture_output=True, text=True)
                if not right:
                    assert run.returncode == 0 and not run.stderr, run.stderr
                    continue
                text = run.stdout + run.stderr if language == "nave" else run.stderr
                line = next(l for l in source.splitlines() if right.strip() in l)
                row[language] = {"bytes": len(text.encode()), "found": run.returncode != 0,
                                 "right_line": compact(line) in compact(text)}
                if "-v" in sys.argv: print(f"--- {title}, {language}\n{text}")
            if row:
                print(f"| {title} | " + " | ".join(
                    "–" if l not in row else f"{row[l]['bytes']} bytes, " + ("not found" if not row[l]["found"] else "right line" if row[l]["right_line"] else "no right line")
                    for l in COMMANDS) + " |")
    del results["No mistake"]
    (ROOT / "benchmarks" / "error-messages-results.json").write_text(json.dumps(results, indent=2) + "\n")


if __name__ == "__main__":
    main()
