"""Compare the time of common tasks in Nave, Python and C.

Run python3 benchmarks/speed.py after make. Words choose tasks by title. The C programs in
speed_c are written as one usually would, with the standard library. All programs do the same work and
must give the same answer. The time of an empty program is subtracted, so the figures
compare the work and not the start of each language. --json prints the results as JSON.
"""
import json
import os
from pathlib import Path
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
}
# The C program of each task in order.
HAND_WRITTEN = ["calls", "numbers", "decimals", "primes", "lists", "records", "sorting", "text", "words", "squares", "write", "read", "steps"]
EMPTY = ("\nunit Main\n    out Int\n    => 1\nend\n", "print(1)\n")


def main():
    chosen = [word for word in sys.argv[1:] if not word.startswith("--")]
    tasks = {title: task for title, task in TASKS.items() if not chosen or any(word in title for word in chosen)}
    compiler = Path(os.environ.get("NAVE", root / "build/nave"))
    with tempfile.TemporaryDirectory() as name:
        directory, jobs = Path(name), {}
        for number, (title, (source, python)) in enumerate({"empty": EMPTY, **tasks}.items()):
            path = directory / f"{number}.nave"
            path.write_text("".join(line + "\n" for line in IMPORTS.splitlines() if f"{line.split()[-1]}." in source) + source)
            for backend in ("native", "c"):
                program = directory / f"{number}{backend}"
                subprocess.run([compiler, "build", path, "-o", program, "--backend", backend], check=True)
                jobs[title, backend] = [program]
            program = directory / f"{number}hand"
            written = root / f"benchmarks/speed_c/{HAND_WRITTEN[list(TASKS).index(title)]}.c" if title in TASKS else directory / "empty.c"
            if title not in TASKS:
                written.write_text('#include <stdio.h>\nint main(void) { puts("1"); }\n')
            subprocess.run([os.environ.get("CC", "cc"), "-O2", "-w", written, "-o", program], check=True)
            jobs[title, "hand"] = [program]
            (directory / f"{number}.py").write_text(python)
            jobs[title, "python"] = ["python3", directory / f"{number}.py"]
        times, answers = {job: [] for job in jobs}, {}
        for _ in range(int(os.environ.get("ROUNDS", "7"))):
            for job, command in jobs.items():
                start = time.perf_counter()
                done = subprocess.run(command, capture_output=True, text=True, check=True)
                times[job].append((time.perf_counter() - start) * 1000)
                if answers.setdefault(job[0], done.stdout) != done.stdout:
                    raise SystemExit(f"{job} gave {done.stdout}, not {answers[job[0]]}")
    median = {job: statistics.median(values) for job, values in times.items()}
    results = {title: {language: round(max(median[title, language] - median["empty", language], 0.1), 1)
                       for language in ("native", "c", "hand", "python")} for title in tasks}
    if "--json" in sys.argv:
        print(json.dumps({"start": {language: round(median["empty", language], 1) for language in ("native", "c", "hand", "python")}, "milliseconds": results}, indent=2))
        return
    print(f"{'milliseconds':44}{'Nave':>8}{'Nave by C':>11}{'C':>8}{'Python':>9}{'Python/Nave':>13}{'Nave/C':>8}")
    for title, row in results.items():
        print(f"{title:44}{row['native']:8.1f}{row['c']:11.1f}{row['hand']:8.1f}{row['python']:9.1f}{row['python'] / row['native']:12.1f}x{row['native'] / row['hand']:7.1f}x")


if __name__ == "__main__":
    main()
