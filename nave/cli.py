"""Command-line interface for the Nave prototype."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile

from .compiler import CompileError, Compiler, parse


def read_program(path):
    source = Path(path).read_text(encoding="utf-8")
    try:
        units = parse(source)
        compiler = Compiler(units)
        code = compiler.compile()
    except CompileError as exc:
        raise CompileError(f"{path}:{exc}") from exc
    return units, compiler, code


def executable_source(code, unit):
    formats = {"Int": 'printf("%lld\\n", result);',
               "Decimal": 'printf("%.17g\\n", result);',
               "Bool": 'puts(result ? "true" : "false");'}
    lines = ["#include <stdio.h>", "#include <stdlib.h>", "#include <errno.h>",
             code, "int main(int argc, char **argv) {",
             f"    if (argc != {len(unit.inputs) + 1}) {{",
             '        fprintf(stderr, "wrong number of arguments\\n"); return 2;', "    }"]
    args = []
    for i, typ in enumerate(unit.inputs.values(), 1):
        name = f"arg_{i}"
        if typ == "Bool":
            lines.extend([f'    int {name};',
                          f'    if (strcmp(argv[{i}], "true") == 0) {name} = 1;',
                          f'    else if (strcmp(argv[{i}], "false") == 0) {name} = 0;',
                          '    else { fprintf(stderr, "expected Bool\\n"); return 2; }'])
        else:
            ctype, parser = ("long long", "strtoll") if typ == "Int" else ("double", "strtod")
            extra = ", 10" if typ == "Int" else ""
            lines.extend([f"    char *end_{i};", "    errno = 0;",
                          f"    {ctype} {name} = {parser}(argv[{i}], &end_{i}{extra});",
                          f'    if (errno || end_{i} == argv[{i}] || *end_{i}) {{ fprintf(stderr, "invalid number\\n"); return 2; }}'])
        args.append(name)
    ctype = {"Int": "long long", "Decimal": "double", "Bool": "int"}[unit.output]
    lines += [f"    {ctype} result = u_{unit.name}({', '.join(args)});",
              "    " + formats[unit.output], "    return 0;", "}"]
    return "#include <string.h>\n" + "\n".join(lines) + "\n"


def native_build(source, output):
    cc = os.environ.get("CC", "cc")
    if not shutil.which(cc):
        raise CompileError(f"C compiler {cc!r} not found; install a C compiler or set CC")
    with tempfile.TemporaryDirectory(prefix="nave-") as tmp:
        path = Path(tmp) / "program.c"
        path.write_text(source, encoding="utf-8")
        result = subprocess.run([cc, "-std=c11", "-O2", "-fwrapv", str(path), "-o", str(output)],
                                capture_output=True, text=True)
        if result.returncode:
            raise CompileError("native compilation failed:\n" + result.stderr)


def main(argv=None):
    parser = argparse.ArgumentParser(prog="nave", description="Nave experimental compiler")
    sub = parser.add_subparsers(dest="command", required=True)
    for command in ("check", "context", "run", "build"):
        p = sub.add_parser(command)
        p.add_argument("file")
        if command == "context":
            p.add_argument("--unit")
            p.add_argument("--json", action="store_true")
            p.add_argument("--deps", action="store_true", help="include transitive dependencies")
            p.add_argument("--source", action="store_true", help="include source for selected units")
        if command in ("run", "build"):
            p.add_argument("--entry", default="Main")
        if command == "run":
            p.add_argument("values", nargs="*")
        if command == "build":
            p.add_argument("-o", "--output", required=True)
    args = parser.parse_args(argv)
    try:
        units, compiler, code = read_program(args.file)
        if args.command == "check":
            print("OK")
        elif args.command == "context":
            if args.unit and args.unit not in units:
                raise CompileError(f"unknown unit {args.unit}")
            context = compiler.context(args.unit, dependencies=args.deps)
            if args.source:
                lines = Path(args.file).read_text(encoding="utf-8").splitlines()
                for item in context:
                    unit = units[item["unit"]]
                    item["source"] = "\n".join(lines[unit.line - 1:unit.end_line])
            if args.json:
                print(json.dumps(context, separators=(",", ":")))
            else:
                for u in context:
                    inputs = " ".join(f"{n}:{t}" for n, t in u["inputs"].items())
                    print(f"unit {u['unit']}")
                    if inputs:
                        print("in " + inputs)
                    print("out " + u["output"])
                    if u["dependencies"]:
                        print("deps " + " ".join(u["dependencies"]))
                    if args.source:
                        print(u["source"])
        else:
            if args.entry not in units:
                raise CompileError(f"unknown entry unit {args.entry}")
            source = executable_source(code, units[args.entry])
            if args.command == "build":
                native_build(source, Path(args.output).resolve())
            else:
                with tempfile.TemporaryDirectory(prefix="nave-run-") as tmp:
                    exe = Path(tmp) / ("program.exe" if os.name == "nt" else "program")
                    native_build(source, exe)
                    return subprocess.run([str(exe), *args.values]).returncode
    except (CompileError, OSError, UnicodeError) as exc:
        print(f"nave: {exc}", file=sys.stderr)
        return 1
    return 0
