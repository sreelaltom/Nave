"""Run p1 to p10 of each folder and compare the texts."""
import subprocess, sys, pathlib
expected = ["IT 62.5, HR 40", "true false", "a3b1c2d2", "5 at 1.5,2", "68 72 66 77 max 77", "pen 7, book 4, lamp 2, refused 1", "Atlas, Zebra", "1 2 3 4 9 10", "tqbf quick", "32768 26"]
for folder in sys.argv[1:]:
    folder = pathlib.Path(folder); good = []
    for i, text in enumerate(expected, 1):
        done = subprocess.run([pathlib.Path(__file__).resolve().parents[2] / "build" / "nave", "run", f"p{i}.nave"], cwd=folder, capture_output=True, text=True, timeout=20)
        good.append(done.stdout.strip() == text)
    print(folder.name, sum(good), "of 10", [i + 1 for i, g in enumerate(good) if not g])
