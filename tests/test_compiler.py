import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import unittest

from nave.compiler import CompileError, Compiler, parse

ROOT = Path(__file__).resolve().parents[1]


def compile_text(source):
    compiler = Compiler(parse(source))
    compiler.compile()
    return compiler


class CompilerTests(unittest.TestCase):
    def test_context_tracks_direct_dependencies(self):
        source = (ROOT / "examples/order.nave").read_text()
        compiler = compile_text(source)
        info = compiler.context("OrderTotal")[0]
        self.assertEqual(info["dependencies"], ["Shipping", "Total"])
        self.assertEqual(info["output"], "Decimal")
        self.assertEqual(info["inputs"]["quantity"], "Int")

    def test_wrong_return_type(self):
        with self.assertRaisesRegex(CompileError, "expected Int, got Bool"):
            compile_text("unit Main\nout Int\n=> true\nend")

    def test_missing_return_on_branch(self):
        with self.assertRaisesRegex(CompileError, "does not return"):
            compile_text("unit Main\nout Int\nif true\n=> 1\nelse\nend\nend")

    def test_bad_call(self):
        source = "unit A\nx: Int\nout Int\n=> x\nend\nunit B\nout Int\n=> A(false)\nend"
        with self.assertRaisesRegex(CompileError, "A expects Int, got Bool"):
            compile_text(source)

    def test_unknown_value(self):
        with self.assertRaisesRegex(CompileError, "3: unknown value missing"):
            compile_text("unit Main\nout Int\n=> missing\nend")

    def test_unreachable_statement(self):
        with self.assertRaisesRegex(CompileError, "unreachable"):
            compile_text("unit Main\nout Int\n=> 1\n=> 2\nend")

    def test_branch_local_scope(self):
        with self.assertRaisesRegex(CompileError, "unknown value x"):
            compile_text("unit Main\nout Int\nif true\nlet x = 1\nelse\nend\n=> x\nend")

    def test_duplicate_unit(self):
        with self.assertRaisesRegex(CompileError, "duplicate unit"):
            compile_text("unit A\nout Int\n=> 1\nend\nunit A\nout Int\n=> 2\nend")

    def test_numeric_promotion(self):
        compile_text("unit Main\nout Decimal\n=> 2 * 3.5\nend")

    @unittest.skipUnless(shutil.which("cc"), "C compiler required")
    def test_native_run_and_build(self):
        cmd = [sys.executable, "-m", "nave"]
        source = "examples/order.nave"
        result = subprocess.run(cmd + ["run", source], cwd=ROOT, capture_output=True, text=True, check=True)
        self.assertEqual(result.stdout.strip(), "63.5")
        result = subprocess.run(cmd + ["run", source, "--entry", "Total", "4.5", "2"],
                                cwd=ROOT, capture_output=True, text=True, check=True)
        self.assertEqual(result.stdout.strip(), "9")
        with tempfile.TemporaryDirectory() as tmp:
            output = str(Path(tmp) / "order")
            subprocess.run(cmd + ["build", source, "-o", output], cwd=ROOT, check=True)
            self.assertEqual(subprocess.check_output([output], text=True).strip(), "63.5")

    def test_json_context(self):
        result = subprocess.run([sys.executable, "-m", "nave", "context", "examples/order.nave",
                                 "--unit", "OrderTotal", "--json"], cwd=ROOT, capture_output=True,
                                text=True, check=True)
        self.assertEqual(json.loads(result.stdout)[0]["unit"], "OrderTotal")

class ContextSourceTests(unittest.TestCase):
    def test_dependency_source_bundle(self):
        result = subprocess.run(
            [sys.executable, "-m", "nave", "context", "examples/order.nave",
             "--unit", "OrderTotal", "--deps", "--source", "--json"],
            cwd=ROOT, capture_output=True, text=True, check=True)
        bundle = json.loads(result.stdout)
        self.assertEqual([item["unit"] for item in bundle], ["OrderTotal", "Shipping", "Total"])
        self.assertTrue(bundle[0]["source"].startswith("unit OrderTotal"))
        self.assertTrue(bundle[0]["source"].endswith("end"))


if __name__ == "__main__":
    unittest.main()
