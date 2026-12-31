import unittest

from benchmarks.token_efficiency import compact_source, synthetic_project, checked
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class BenchmarkTests(unittest.TestCase):
    def test_compaction_preserves_generated_code(self):
        source = (ROOT / "examples/order.nave").read_text(encoding="utf-8")
        self.assertEqual(checked(source).compile(), checked(compact_source(source)).compile())

    def test_synthetic_dependency_selection(self):
        compiler = checked(synthetic_project())
        self.assertEqual([u["unit"] for u in compiler.context("Main", dependencies=True)],
                         ["Main", "Item042", "Multiply"])


if __name__ == "__main__":
    unittest.main()
