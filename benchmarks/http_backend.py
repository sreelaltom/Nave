"""Measure examples/backend on both backends and the same API with Python's http.server.

python3 benchmarks/http_backend.py [--soak SECONDS]
Takes about a minute. --soak adds a long run that changes tasks and records memory over time.
"""
import json
from pathlib import Path
import platform
import statistics
import subprocess
import sys
import tempfile
import time

root = Path(__file__).resolve().parents[1]
example = root / "examples/backend/main.nave"
SECONDS, ROUNDS, TASKS = 2, 3, 20
LOADS = {
    "get_one": ("GET", "/tasks/10", "", 32),
    "get_one_single_client": ("GET", "/tasks/10", "", 1),
    "list_20": ("GET", "/tasks", "", 32),
    "change_and_store": ("PUT", "/tasks/10", '{"title": "Buy more tea", "done": true}', 32),
}


def status(process, name):
    for line in Path(f"/proc/{process.pid}/status").read_text().splitlines():
        if line.startswith(name):
            return int(line.split()[1])


class Server:
    def __init__(self, command, directory):
        file = Path(directory) / "tasks.json"
        file.write_text(json.dumps({"next": TASKS + 1, "tasks": [{"id": i, "title": f"Task {i}", "done": False} for i in range(1, TASKS + 1)]}))
        start = time.perf_counter()
        self.process = subprocess.Popen([*map(str, command), "0", str(file)], stdout=subprocess.PIPE, text=True)
        self.port = self.process.stdout.readline().strip().rsplit(":", 1)[1]
        self.start_ms = (time.perf_counter() - start) * 1000

    def load(self, tool, method, path, body, clients, seconds):
        out = subprocess.run([tool, self.port, str(clients), str(seconds), method, path, body], check=True, capture_output=True, text=True).stdout
        requests, failed, median, slow = map(int, out.split())
        assert failed == 0, out
        return requests / seconds, median, slow

    def stop(self):
        self.process.kill()
        self.process.communicate()


def main():
    soak = float(sys.argv[sys.argv.index("--soak") + 1]) if "--soak" in sys.argv else 0
    results = {"machine": platform.machine(), "python": platform.python_version(), "seconds_per_run": SECONDS, "rounds": ROUNDS,
               "storage": subprocess.run(["findmnt", "-T", tempfile.gettempdir(), "-no", "FSTYPE"], capture_output=True, text=True).stdout.strip(),
               "load_generator": "one thread on the same computer, closed loop, keep-alive"}
    with tempfile.TemporaryDirectory() as directory:
        tool = f"{directory}/load"
        subprocess.run(["cc", "-O2", "-o", tool, root / "benchmarks/v06/load.c"], check=True)
        commands = {"python": [sys.executable, root / "benchmarks/v06/tasks_server.py"]}
        for backend in ("native", "c"):
            times = []
            for _ in range(3):
                start = time.perf_counter()
                subprocess.run([root / "build/nave", "build", example, "--backend", backend, "-o", f"{directory}/{backend}"], check=True)
                times.append((time.perf_counter() - start) * 1000)
            commands[backend] = [f"{directory}/{backend}"]
            results[backend] = {"compile_ms": round(statistics.median(times), 1), "file_bytes": Path(f"{directory}/{backend}").stat().st_size}
        results["python"] = {}
        seen = {name: {load: [] for load in LOADS} for name in commands}
        for _ in range(ROUNDS):
            for name, command in commands.items():
                server = Server(command, directory)
                results[name]["start_ms"] = round(server.start_ms, 1)
                results[name]["memory_idle_kb"] = status(server.process, "VmRSS")
                for load, (method, path, body, clients) in LOADS.items():
                    seen[name][load].append(server.load(tool, method, path, body, clients, SECONDS if clients > 1 else 1))
                results[name]["memory_peak_kb"] = status(server.process, "VmHWM")
                server.stop()
        for name in commands:
            for load, runs in seen[name].items():
                results[name][load] = dict(zip(("requests_per_second", "median_us", "p99_us"), (round(statistics.median(v)) for v in zip(*runs))))
        if soak:
            for name in ("native", "c"):
                server = Server(commands[name], directory)
                memory, total = [], 0
                for _ in range(10):
                    total += server.load(tool, *LOADS["list_20"], soak / 20)[0] * soak / 20
                    total += server.load(tool, *LOADS["change_and_store"], soak / 20)[0] * soak / 20
                    memory.append(status(server.process, "VmRSS"))
                results[name]["soak"] = {"seconds": soak, "requests": round(total), "memory_kb": memory}
                server.stop()
    print(json.dumps(results, indent=2))


if __name__ == "__main__":
    main()
