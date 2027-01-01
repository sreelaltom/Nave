"""Measure context size for the core example. Token counts require tiktoken."""
import json
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[1]
example = root / "examples/std/core.nave"
full = example.read_text() + "\n" + (root / "std/core.nave").read_text()
compact = subprocess.check_output(
    [str(root / "build/nave"), "context", str(example), "--unit", "Main",
     "--deps", "--source", "--compact"], text=True
)
result = {"utf8_bytes": {"full": len(full.encode()), "compact": len(compact.encode())}}
try:
    import tiktoken
except ImportError:
    result["tokens"] = "unavailable: install tiktoken"
else:
    encoding = tiktoken.get_encoding("o200k_base")
    result["o200k_base"] = {"full": len(encoding.encode(full)),
                            "compact": len(encoding.encode(compact))}
print(json.dumps(result, indent=2))
