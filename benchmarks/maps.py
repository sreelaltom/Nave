"""Compare maps with Python dictionaries, and with searching a list of records.

Run python3 benchmarks/maps.py after make. Times include process startup.
"""
import os
from pathlib import Path
import statistics
import subprocess
import tempfile
import time

nave = Path(__file__).resolve().parents[1] / "build/nave"
PROGRAMS = {
'count 1M words':('''import "std/collections.nave" as items
import "std/math.nave" as math
unit Main
    out Int
    var counts = Map[Text, Int]()
    var x = 1
    for i in items.RangeInt(0, 1000000)
        set x = (x * 1103515245 + 12345) % 2147483648
        let word = "w" + toText(x % 50000)
        set counts = put(counts, word, get(counts, word, 0) + 1)
    end
    => size(counts) + counts["w7"]
end
''','''x=1;c={}
for i in range(1000000):
    x=(x*1103515245+12345)%2147483648
    w="w"+str(x%50000)
    c[w]=c.get(w,0)+1
print(len(c)+c["w7"])
'''),
'fill and read 1M ints':('''import "std/collections.nave" as items
unit Main
    out Int
    var squares = Map[Int, Int]()
    for i in items.RangeInt(0, 1000000)
        set squares = put(squares, i * 7, i)
    end
    var total = 0
    for i in items.RangeInt(0, 1000000)
        set total = total + squares[i * 7]
    end
    => total
end
''','''m={}
for i in range(1000000): m[i*7]=i
t=0
for i in range(1000000): t+=m[i*7]
print(t)
'''),
'find 2000 names, map':('''import "std/collections.nave" as items
unit Main
    out Int
    var prices = Map[Text, Int]()
    for i in items.RangeInt(0, 2000)
        set prices = put(prices, "item" + toText(i), i)
    end
    var total = 0
    for i in items.RangeInt(0, 20000)
        set total = total + prices["item" + toText(i % 2000)]
    end
    => total
end
''','''m={}
for i in range(2000): m["item"+str(i)]=i
print(sum(m["item"+str(i%2000)] for i in range(20000)))
'''),
'find 2000 names, list':('''import "std/collections.nave" as items
record Price
    name: Text
    cents: Int
end
unit Find
    prices: List[Price]
    name: Text
    out Int
    for price in prices
        if price.name == name
            => price.cents
        end
    end
    => 0
end
unit Main
    out Int
    var prices = List[Price]()
    for i in items.RangeInt(0, 2000)
        set prices = append(prices, Price("item" + toText(i), i))
    end
    var total = 0
    for i in items.RangeInt(0, 20000)
        set total = total + Find(prices, "item" + toText(i % 2000))
    end
    => total
end
''',None),
'change an old map 1000 times':("""import "std/collections.nave" as items
unit Main
    out Int
    var base = Map[Int, Int]()
    for i in items.RangeInt(0, 10000)
        set base = put(base, i, i)
    end
    var total = 0
    for i in items.RangeInt(0, 1000)
        set total = total + size(put(base, -i, i))
    end
    => total
end
""","""b={i:i for i in range(10000)}
t=0
for i in range(1000):
    c=dict(b); c[-i]=i; t+=len(c)
print(t)
""")}

with tempfile.TemporaryDirectory() as name:
    directory, jobs = Path(name), {}
    for number, (title, (source, python)) in enumerate(PROGRAMS.items()):
        path = directory / f"{number}.nave"
        path.write_text(source)
        for backend in ("native", "c"):
            program = directory / f"{number}{backend}"
            subprocess.run([nave, "build", path, "-o", program, "--backend", backend], check=True)
            jobs[title, backend] = [program]
        if python:
            (directory / f"{number}.py").write_text(python)
            jobs[title, "python"] = ["python3", directory / f"{number}.py"]
    times, answers = {job: [] for job in jobs}, {}
    for _ in range(15):
        for job, command in jobs.items():
            start = time.perf_counter()
            done = subprocess.run(command, capture_output=True, text=True, check=True)
            times[job].append((time.perf_counter() - start) * 1000)
            if answers.setdefault(job[0], done.stdout) != done.stdout:
                raise SystemExit(f"{job} gave {done.stdout}")
    for (title, language), values in times.items():
        print(f"{title:30} {language:8} {statistics.median(values):8.1f} ms")
