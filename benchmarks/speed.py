"""Compare Nave with Python, C, C++, Go, Rust and Java on common tasks.

Run python3 benchmarks/speed.py after make. Words choose tasks by title. Languages that are not installed are
left out. The programs in the speed_ folders are written as one usually would, with the standard library. All
programs do the same work and must give the same answer. The time of an empty program is subtracted, so the
figures compare the work and not the start of each language, which is shown apart. --json prints the results
as JSON, and --tokens counts the model tokens of each program with tiktoken. ROUNDS sets how often each
program runs.
"""
import json
import os
from pathlib import Path
import shutil
import statistics
import subprocess
import sys
import tempfile
import time

root = Path(__file__).resolve().parents[1]
IMPORTS = "".join(f'import "std/{name}.nave" as {name}\n' for name in ("collections", "math", "text", "json"))
# Title: the Nave program without imports, and the Python program.
TASKS = {
    "calls: recursive Fibonacci of 32": ("""
unit Fib
    n: Int
    out Int
    if n < 2
        => n
    end
    => Fib(n - 1) + Fib(n - 2)
end
unit Main
    out Int
    => Fib(32)
end
""", """
def fib(n):
    if n < 2:
        return n
    return fib(n - 1) + fib(n - 2)
print(fib(32))
"""),
    "numbers: 10 million steps of a loop": ("""
unit Main
    out Int
    var x = 1
    var total = 0
    for i in collections.RangeInt(0, 10000000)
        set x = (x * 1103515245 + 12345) % 2147483648
        if x % 3 == 0
            set total = total + i
        end
    end
    => total
end
""", """
def main():
    x = 1
    total = 0
    for i in range(10000000):
        x = (x * 1103515245 + 12345) % 2147483648
        if x % 3 == 0:
            total += i
    return total
print(main())
"""),
    "decimals: a point moving 5 million steps": ("""
unit Main
    out Text
    var x = 1.0
    var y = 0.0
    for i in collections.RangeInt(0, 5000000)
        let speed = 1.0 - (x * x + y * y)
        set x = x - y * 0.001
        set y = y + x * 0.001 + speed * 0.0001
    end
    => toText(x, 9)
end
""", """
def main():
    x = 1.0
    y = 0.0
    for i in range(5000000):
        speed = 1.0 - (x * x + y * y)
        x = x - y * 0.001
        y = y + x * 0.001 + speed * 0.0001
    return f"{x:.9f}"
print(main())
"""),
    "primes: test the numbers to 300,000": ("""
unit IsPrime
    n: Int
    divisor: Int
    out Bool
    if divisor * divisor > n
        => true
    end
    if n % divisor == 0
        => false
    end
    => IsPrime(n, divisor + 1)
end
unit Main
    out Int
    var count = 0
    for n in collections.RangeInt(2, 300000)
        if IsPrime(n, 2)
            set count = count + 1
        end
    end
    => count
end
""", """
def is_prime(n):
    divisor = 2
    while divisor * divisor <= n:
        if n % divisor == 0:
            return False
        divisor += 1
    return True
print(sum(1 for n in range(2, 300000) if is_prime(n)))
"""),
    "lists: multiply two 160 by 160 matrices": ("""
unit Make
    length: Int
    seed: Int
    out List[List[Int]]
    var rows = List[List[Int]]()
    for i in collections.RangeInt(0, length)
        var row = List[Int]()
        for j in collections.RangeInt(0, length)
            set row = append(row, (i * seed + j) % 10)
        end
        set rows = append(rows, row)
    end
    => rows
end
unit Main
    out Int
    let a = Make(160, 3)
    let b = Make(160, 7)
    var total = 0
    for i in collections.RangeInt(0, 160)
        for j in collections.RangeInt(0, 160)
            var sum = 0
            for k in collections.RangeInt(0, 160)
                set sum = sum + a[i][k] * b[k][j]
            end
            set total = total + sum % 7
        end
    end
    => total
end
""", """
def make(size, seed):
    return [[(i * seed + j) % 10 for j in range(size)] for i in range(size)]
def main():
    a = make(160, 3)
    b = make(160, 7)
    total = 0
    for i in range(160):
        for j in range(160):
            sum = 0
            for k in range(160):
                sum += a[i][k] * b[k][j]
            total += sum % 7
    return total
print(main())
"""),
    "records: make and add up 1 million": ("""
record Sale
    id: Int
    price: Decimal
    count: Int
end
unit Main
    out Text
    var sales = List[Sale]()
    for i in collections.RangeInt(0, 1000000)
        set sales = append(sales, Sale(i, i * 0.5, i % 7))
    end
    var total = 0.0
    for sale in sales
        if sale.count > 2
            set total = total + sale.price * sale.count
        end
    end
    => toText(total, 1)
end
""", """
from dataclasses import dataclass
@dataclass(frozen=True, slots=True)
class Sale:
    id: int
    price: float
    count: int
def main():
    sales = []
    for i in range(1000000):
        sales.append(Sale(i, i * 0.5, i % 7))
    total = 0.0
    for sale in sales:
        if sale.count > 2:
            total += sale.price * sale.count
    return f"{total:.1f}"
print(main())
"""),
    "sorting: 300,000 numbers": ("""
unit Main
    out Int
    var x = 1
    var values = List[Int]()
    for i in collections.RangeInt(0, 300000)
        set x = (x * 1103515245 + 12345) % 2147483648
        set values = append(values, x)
    end
    let sorted = collections.SortInt(values)
    => sorted[0] + sorted[150000]
end
""", """
def main():
    x = 1
    values = []
    for i in range(300000):
        x = (x * 1103515245 + 12345) % 2147483648
        values.append(x)
    values = sorted(values)
    return values[0] + values[150000]
print(main())
"""),
    "text: make, join and split 1 million words": ("""
unit Main
    out Int
    var words = List[Text]()
    for i in collections.RangeInt(0, 1000000)
        set words = append(words, "w" + toText(i % 1000))
    end
    var total = 0
    for word in splitText(joinText(words, " "), " ")
        if word == "w7" or text.EndsWith(word, "99")
            set total = total + size(word)
        end
    end
    => total
end
""", """
def main():
    words = []
    for i in range(1000000):
        words.append("w" + str(i % 1000))
    total = 0
    for word in " ".join(words).split(" "):
        if word == "w7" or word.endswith("99"):
            total += len(word)
    return total
print(main())
"""),
    "maps: count 1 million words": ("""
unit Main
    out Int
    var counts = Map[Text, Int]()
    var x = 1
    for i in collections.RangeInt(0, 1000000)
        set x = (x * 1103515245 + 12345) % 2147483648
        let word = "w" + toText(x % 50000)
        set counts = put(counts, word, get(counts, word, 0) + 1)
    end
    => size(counts) + counts["w7"]
end
""", """
def main():
    counts = {}
    x = 1
    for i in range(1000000):
        x = (x * 1103515245 + 12345) % 2147483648
        word = "w" + str(x % 50000)
        counts[word] = counts.get(word, 0) + 1
    return len(counts) + counts["w7"]
print(main())
"""),
    "maps: fill and read 1 million numbers": ("""
unit Main
    out Int
    var squares = Map[Int, Int]()
    for i in collections.RangeInt(0, 1000000)
        set squares = put(squares, i * 7, i)
    end
    var total = 0
    for i in collections.RangeInt(0, 1000000)
        set total = total + squares[i * 7]
    end
    => total
end
""", """
def main():
    squares = {}
    for i in range(1000000):
        squares[i * 7] = i
    total = 0
    for i in range(1000000):
        total += squares[i * 7]
    return total
print(main())
"""),
    "JSON: write 200,000 records": ("""
record Item
    id: Int
    name: Text
    tags: List[Int]
end
unit Main
    out Int
    var items = List[Item]()
    for i in collections.RangeInt(0, 200000)
        set items = append(items, Item(i, "item " + toText(i), [i, 1]))
    end
    => size(toJson(items))
end
""", """
import json
def main():
    items = []
    for i in range(200000):
        items.append({"id": i, "name": "item " + str(i), "tags": [i, 1]})
    return len(json.dumps(items, separators=(",", ":")))
print(main())
"""),
    "JSON: read 50,000 records": ("""
unit Main
    out Int
    var parts = List[Text]()
    for i in collections.RangeInt(0, 50000)
        set parts = append(parts, toJson(id: i, name: "item " + toText(i), price: i * 0.5))
    end
    let document = json.Parse("[" + joinText(parts, ",") + "]").value
    var total = 0
    for item in json.Children(document, 0)
        set total = total + text.ParseInt(document.nodes[json.Member(document, item, "id").value].value).value
    end
    => total
end
""", """
import json
def main():
    parts = []
    for i in range(50000):
        parts.append(json.dumps({"id": i, "name": "item " + str(i), "price": i * 0.5}))
    return sum(item["id"] for item in json.loads("[" + ",".join(parts) + "]"))
print(main())
"""),
    "while: halve or triple, up to 300,000": ("""
unit Longest
    limit: Int
    out Int
    var best = 0
    var start = 1
    while start < limit
        var n = start
        var steps = 0
        while n != 1
            if n % 2 == 0
                set n = n / 2
            else
                set n = n * 3 + 1
            end
            set steps = steps + 1
        end
        if steps > best
            set best = steps
        end
        set start = start + 1
    end
    => best
end
unit Main
    out Int
    => Longest(300000)
end
""", """
def main(limit):
    best=0; start=1
    while start<limit:
        n=start; k=0
        while n!=1:
            if n%2==0: n//=2
            else: n=n*3+1
            k+=1
        if k>best: best=k
        start+=1
    return best
print(main(300000))
"""),
    "trees: build and count 40 trees of 131,071": ("""
record Node
    children: List[Node]
end
unit Build
    depth: Int
    out Node
    if depth == 0
        => Node([])
    end
    => Node([Build(depth - 1), Build(depth - 1)])
end
unit Count
    node: Node
    out Int
    var total = 1
    for child in node.children
        set total = total + Count(child)
    end
    => total
end
unit Main
    out Int
    var total = 0
    for i in collections.RangeInt(0, 40)
        set total = total + Count(Build(16))
    end
    => total
end
""", """
class Node:
    def __init__(self, children):
        self.children = children
def build(depth):
    if depth == 0:
        return Node([])
    return Node([build(depth - 1), build(depth - 1)])
def count(node):
    return 1 + sum(count(child) for child in node.children)
print(sum(count(build(16)) for _ in range(40)))
"""),
    "short: make and drop 3 million texts": ("""
unit Main
    out Int
    var total = 0
    for i in collections.RangeInt(0, 3000000)
        let label = "item " + toText(i) + ": " + toText(i * 7)
        set total = total + size(label)
    end
    => total
end
""", """
def main():
    total = 0
    for i in range(3000000):
        label = f"item {i}: {i * 7}"
        total += len(label)
    return total
print(main())
"""),
    "hold: keep 5 million numbers": ("""
unit Main
    out Int
    var numbers = List[Int]()
    for i in collections.RangeInt(0, 5000000)
        set numbers = append(numbers, i * 3 % 1000003)
    end
    var total = 0
    for number in numbers
        set total = total + number
    end
    => total + numbers[4000000]
end
""", """
def main():
    numbers = []
    for i in range(5000000):
        numbers.append(i * 3 % 1000003)
    total = 0
    for number in numbers:
        total += number
    return total + numbers[4000000]
print(main())
"""),
}
# The name of the program of each task in the speed_ folders, in order.
NAMES = ["calls", "numbers", "decimals", "primes", "lists", "records", "sorting", "text", "words", "squares", "write", "read", "steps", "trees", "short", "hold"]
EMPTY = {
    "nave": "\nunit Main\n    out Int\n    => 1\nend\n",
    "py": "print(1)\n",
    "c": '#include <stdio.h>\nint main(void) { puts("1"); }\n',
    "cpp": '#include <iostream>\nint main() { std::cout << "1\\n"; }\n',
    "go": 'package main\n\nimport "fmt"\n\nfunc main() {\n\tfmt.Println(1)\n}\n',
    "rs": 'fn main() {\n    println!("1");\n}\n',
    "java": "class Main {\n    public static void main(String[] args) {\n        System.out.println(1);\n    }\n}\n",
}
NAVE = str(os.environ.get("NAVE", root / "build/nave"))
# The file ending, the tool that must be installed, how to build and how to run. {} is the path without the ending.
LANGUAGES = {
    "Nave": ("nave", NAVE, [NAVE, "build", "{}.nave", "-o", "{}.native", "--backend", "native"], ["{}.native"]),
    "Nave by C": ("nave", "cc", [NAVE, "build", "{}.nave", "-o", "{}.byc", "--backend", "c"], ["{}.byc"]),
    "C": ("c", "cc", ["cc", "-O2", "-w", "{}.c", "-o", "{}.fromc"], ["{}.fromc"]),
    "C++": ("cpp", "c++", ["c++", "-O2", "-w", "{}.cpp", "-o", "{}.fromcpp"], ["{}.fromcpp"]),
    "Go": ("go", "go", ["go", "build", "-o", "{}.fromgo", "{}.go"], ["{}.fromgo"]),
    "Rust": ("rs", "rustc", ["rustc", "--edition", "2021", "-C", "opt-level=3", "{}.rs", "-o", "{}.fromrust"], ["{}.fromrust"]),
    "Java": ("java", "javac", ["javac", "-d", "{}.classes", "{}.java"], ["java", "-cp", "{}.classes", "Main"]),
    "Python": ("py", "python3", None, ["python3", "{}.py"]),
}
FOLDERS = {"c": "speed_c", "cpp": "speed_cpp", "go": "speed_go", "rs": "speed_rust", "java": "speed_java"}


def source_of(title, ending):
    """The program of a task, or None when the standard library of the language lacks what it needs."""
    if title == "empty":
        return EMPTY[ending]
    nave, python = TASKS[title]
    if ending == "nave":
        return "".join(line + "\n" for line in IMPORTS.splitlines() if f"{line.split()[-1]}." in nave) + nave
    if ending == "py":
        return python
    path = root / "benchmarks" / FOLDERS[ending] / f"{NAMES[list(TASKS).index(title)]}.{ending}"
    return path.read_text() if path.exists() else None


def token_counter():
    """Counts model tokens. The first use downloads the table of o200k_base."""
    import tiktoken
    encoding = tiktoken.get_encoding("o200k_base")
    return lambda text: len(encoding.encode(text.strip()))


def measure(tasks, languages, rounds):
    """Gives the run times, build times and peak memory of each title and language."""
    times, builds, memory, answers, commands = {}, {}, {}, {}, {}
    with tempfile.TemporaryDirectory() as name:
        for number, title in enumerate(tasks):
            for language in languages:
                ending, _, build, run = LANGUAGES[language]
                source = source_of(title, ending)
                if source is None:
                    continue
                base = f"{name}/p{number}"
                Path(f"{base}.{ending}").write_text(source)
                job = title, language
                # A new comment each time, because Go and Nave keep what they built before.
                for turn in range((3 if title == "empty" else 1) if build else 0):
                    Path(f"{base}.{ending}").write_text(f"{source}\n{'#' if ending == 'nave' else '//'} {time.time_ns()}\n")
                    start = time.perf_counter()
                    subprocess.run([part.replace("{}", base) for part in build], check=True)
                    builds.setdefault(job, []).append((time.perf_counter() - start) * 1000)
                commands[job] = [part.replace("{}", base) for part in run]
        for _ in range(rounds):
            for job, command in commands.items():
                start = time.perf_counter()
                done = subprocess.run(command, capture_output=True, text=True, check=True)
                times.setdefault(job, []).append((time.perf_counter() - start) * 1000)
                if answers.setdefault(job[0], done.stdout) != done.stdout:
                    raise SystemExit(f"{job} gave {done.stdout}, not {answers[job[0]]}")
        if shutil.which("/usr/bin/time"):
            for job, command in commands.items():
                done = subprocess.run(["/usr/bin/time", "-f", "%M", *command], capture_output=True, text=True, check=True)
                memory[job] = round(int(done.stderr.split()[-1]) / 1024, 1)
    middle = lambda found: {job: statistics.median(values) for job, values in found.items()}
    return middle(times), middle(builds), memory


def show(title, languages, rows, places=0):
    print(f"\n{title:44}" + "".join(f"{language:>11}" for language in languages))
    for name, row in rows.items():
        print(f"{name:44}" + "".join(f"{row[language]:11.{places}f}" if language in row else f"{'-':>11}" for language in languages))


def main():
    chosen = [word for word in sys.argv[1:] if not word.startswith("--")]
    titles = [title for title in TASKS if not chosen or any(word in title for word in chosen)]
    languages = [language for language, (_, tool, _, _) in LANGUAGES.items() if shutil.which(tool)]
    times, builds, memory = measure(["empty", *titles], languages, int(os.environ.get("ROUNDS", "7")))
    count = token_counter() if "--tokens" in sys.argv else None
    sources = {title: {language: source_of(title, LANGUAGES[language][0]) for language in languages if language != "Nave by C"}
               for title in titles}
    sizes = {title: {language: len(source.strip().encode()) for language, source in row.items() if source} for title, row in sources.items()}
    tokens = {title: {language: count(source) for language, source in row.items() if source} for title, row in sources.items()} if count else {}
    work = {title: {language: round(max(times[title, language] - times["empty", language], 0.1), 1) for language in languages
                    if (title, language) in times} for title in titles}
    others = {"start of an empty program, ms": {language: round(times["empty", language], 1) for language in languages},
              "build of an empty program, ms": {language: round(builds["empty", language], 1) for language in languages if ("empty", language) in builds},
              "memory of an empty program, MB": {language: memory["empty", language] for language in languages if ("empty", language) in memory},
              "build of a task, median, ms": {language: round(statistics.median(builds[title, language] for title in titles if (title, language) in builds), 1)
                                              for language in languages if any((title, language) in builds for title in titles)}}
    used = {title: {language: memory[title, language] for language in languages if (title, language) in memory} for title in titles}
    if "--json" in sys.argv:
        print(json.dumps({"milliseconds": work, "programs": others, "megabytes": used, "bytes": sizes, "tokens": tokens}, indent=2))
        return
    show("run time in milliseconds", languages, work, 1)
    show("programs", languages, others, 1)
    show("peak memory in megabytes", languages, used)
    show("source size in bytes", languages, sizes)
    if tokens:
        show("source size in tokens", languages, tokens)


if __name__ == "__main__":
    main()
