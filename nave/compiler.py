"""A small, line-oriented Nave compiler targeting C."""
import ast
import keyword
import re
from dataclasses import dataclass, field


class CompileError(Exception):
    pass


@dataclass
class Line:
    text: str
    number: int


@dataclass
class Unit:
    name: str
    line: int
    end_line: int = 0
    inputs: dict = field(default_factory=dict)
    output: str = ""
    body: list = field(default_factory=list)
    deps: set = field(default_factory=set)


TYPES = {"Int": "long long", "Decimal": "double", "Bool": "int"}
IDENT = r"[A-Za-z_][A-Za-z_0-9]*"
RESERVED = {"unit", "out", "end", "let", "if", "else", "uses", "true", "false"}


def fail(line, message):
    raise CompileError(f"{line}: {message}")


def valid_name(name, line):
    if name in RESERVED or name in TYPES or keyword.iskeyword(name):
        fail(line, f"reserved name {name}")


def parse(source):
    lines = [Line(s.split("#", 1)[0].strip(), i)
             for i, s in enumerate(source.splitlines(), 1)]
    lines = [line for line in lines if line.text]
    units = {}
    i = 0
    while i < len(lines):
        line = lines[i]
        match = re.fullmatch(rf"unit\s+({IDENT})", line.text)
        if not match:
            fail(line.number, "expected 'unit Name'")
        name = match[1]
        valid_name(name, line.number)
        if name in units:
            fail(line.number, f"duplicate unit {name}")
        unit = Unit(name, line.number)
        units[name] = unit
        i += 1
        while i < len(lines):
            line = lines[i]
            match = re.fullmatch(rf"({IDENT})\s*:\s*({IDENT})", line.text)
            if not match:
                break
            param, typ = match.groups()
            valid_name(param, line.number)
            if param in unit.inputs:
                fail(line.number, f"duplicate input {param}")
            if typ not in TYPES:
                fail(line.number, f"unknown type {typ}")
            unit.inputs[param] = typ
            i += 1
        if i >= len(lines):
            fail(unit.line, "missing output contract")
        line = lines[i]
        match = re.fullmatch(rf"out\s+({IDENT})", line.text)
        if not match or match[1] not in TYPES:
            fail(line.number, "expected 'out Int', 'out Decimal', or 'out Bool'")
        unit.output = match[1]
        i += 1
        unit.body, i = parse_block(lines, i)
        if i >= len(lines) or lines[i].text != "end":
            fail(unit.line, "missing unit end")
        unit.end_line = lines[i].number
        i += 1
    if not units:
        fail(1, "expected at least one unit")
    return units


def parse_block(lines, i):
    statements = []
    while i < len(lines):
        line = lines[i]
        s = line.text
        if s in ("end", "else"):
            break
        if s.startswith("if "):
            yes, j = parse_block(lines, i + 1)
            if j >= len(lines) or lines[j].text != "else":
                fail(line.number, "if requires else")
            no, j = parse_block(lines, j + 1)
            if j >= len(lines) or lines[j].text != "end":
                fail(line.number, "missing if end")
            statements.append(("if", line.number, s[3:].strip(), yes, no))
            i = j + 1
            continue
        match = re.fullmatch(rf"let\s+({IDENT})\s*=\s*(.+)", s)
        if match:
            valid_name(match[1], line.number)
            statements.append(("let", line.number, match[1], match[2]))
        elif s.startswith("=>"):
            statements.append(("return", line.number, s[2:].strip()))
        else:
            fail(line.number, "expected let, if, or =>")
        i += 1
    return statements, i


def compatible(actual, expected):
    return actual == expected or (actual == "Int" and expected == "Decimal")


def c_name(name):
    return "n_" + name


class Compiler:
    def __init__(self, units):
        self.units = units

    def expression(self, source, env, unit, line):
        try:
            tree = ast.parse(source, mode="eval").body
        except (SyntaxError, ValueError):
            fail(line, "invalid expression")

        def visit(node):
            if isinstance(node, ast.Constant):
                if type(node.value) is bool:
                    return "Bool", "1" if node.value else "0"
                if type(node.value) is int:
                    if not 0 <= node.value <= 9223372036854775807:
                        fail(line, "integer literal outside Int range")
                    return "Int", str(node.value) + "LL"
                if type(node.value) is float:
                    import math
                    if not math.isfinite(node.value):
                        fail(line, "non-finite decimal literal")
                    return "Decimal", repr(node.value)
            if isinstance(node, ast.Name):
                if node.id in ("true", "false"):
                    return "Bool", "1" if node.id == "true" else "0"
                if node.id not in env:
                    fail(line, f"unknown value {node.id}")
                return env[node.id], c_name(node.id)
            if isinstance(node, ast.UnaryOp) and isinstance(node.op, (ast.USub, ast.UAdd, ast.Not)):
                typ, code = visit(node.operand)
                if isinstance(node.op, ast.Not):
                    if typ != "Bool":
                        fail(line, "not requires Bool")
                    return "Bool", f"(!{code})"
                if typ not in ("Int", "Decimal"):
                    fail(line, "numeric unary operator requires a number")
                op = "-" if isinstance(node.op, ast.USub) else "+"
                return typ, f"({op}{code})"
            if isinstance(node, ast.BinOp) and type(node.op) in (ast.Add, ast.Sub, ast.Mult):
                a, x = visit(node.left)
                b, y = visit(node.right)
                if a not in ("Int", "Decimal") or b not in ("Int", "Decimal"):
                    fail(line, "expected numeric operands")
                op = {ast.Add: "+", ast.Sub: "-", ast.Mult: "*"}[type(node.op)]
                typ = "Decimal" if "Decimal" in (a, b) else "Int"
                return typ, f"({x} {op} {y})"
            if isinstance(node, ast.Compare) and len(node.ops) == 1:
                a, x = visit(node.left)
                b, y = visit(node.comparators[0])
                ops = {ast.Eq: "==", ast.NotEq: "!=", ast.Lt: "<", ast.LtE: "<=", ast.Gt: ">", ast.GtE: ">="}
                op = ops.get(type(node.ops[0]))
                if not op or not (a == b == "Bool" and op in ("==", "!=") or
                                  a in ("Int", "Decimal") and b in ("Int", "Decimal")):
                    fail(line, "invalid comparison")
                return "Bool", f"({x} {op} {y})"
            if isinstance(node, ast.Call) and isinstance(node.func, ast.Name) and not node.keywords:
                name = node.func.id
                if name not in self.units:
                    fail(line, f"unknown unit {name}")
                target = self.units[name]
                if len(node.args) != len(target.inputs):
                    fail(line, f"{name} expects {len(target.inputs)} arguments")
                args = []
                for arg, expected in zip(node.args, target.inputs.values()):
                    actual, code = visit(arg)
                    if not compatible(actual, expected):
                        fail(line, f"{name} expects {expected}, got {actual}")
                    # Convert before the call, as required by the C prototype.
                    args.append(f"(({TYPES[expected]})({code}))" if actual != expected else code)
                unit.deps.add(name)
                return target.output, f"u_{name}({', '.join(args)})"
            fail(line, "unsupported expression")

        return visit(tree)

    def block(self, statements, env, unit, indent=1):
        result = []
        returned = False
        pad = "    " * indent
        for statement in statements:
            kind, line, *parts = statement
            if returned:
                fail(line, "unreachable statement")
            if kind == "let":
                name, expr = parts
                if name in env:
                    fail(line, f"duplicate value {name}")
                typ, code = self.expression(expr, env, unit, line)
                env[name] = typ
                result.append(f"{pad}{TYPES[typ]} {c_name(name)} = {code};")
            elif kind == "return":
                typ, code = self.expression(parts[0], env, unit, line)
                if not compatible(typ, unit.output):
                    fail(line, f"expected {unit.output}, got {typ}")
                result.append(f"{pad}return {code};")
                returned = True
            else:
                cond, yes, no = parts
                typ, code = self.expression(cond, env, unit, line)
                if typ != "Bool":
                    fail(line, "if requires Bool")
                ycode, yr = self.block(yes, env.copy(), unit, indent + 1)
                ncode, nr = self.block(no, env.copy(), unit, indent + 1)
                result.extend([f"{pad}if ({code}) {{", *ycode, f"{pad}}} else {{", *ncode, f"{pad}}}"])
                returned = yr and nr
        return result, returned

    def compile(self):
        bodies = []
        declarations = []
        for unit in self.units.values():
            params = ", ".join(f"{TYPES[t]} {c_name(n)}" for n, t in unit.inputs.items()) or "void"
            signature = f"{TYPES[unit.output]} u_{unit.name}({params})"
            declarations.append(signature + ";")
            unit.deps.clear()
            body, returned = self.block(unit.body, unit.inputs.copy(), unit)
            if not returned:
                fail(unit.line, f"{unit.name} does not return on every path")
            bodies.append("\n".join([signature + " {", *body, "}"]))
        return "\n\n".join(["\n".join(declarations), *bodies])

    def context(self, name=None, dependencies=False):
        names = [name] if name else list(self.units)
        if dependencies:
            seen = set(names)
            for current in names:
                for dep in sorted(self.units[current].deps):
                    if dep not in seen:
                        seen.add(dep)
                        names.append(dep)
        selected = [self.units[n] for n in names]
        return [{"unit": u.name, "inputs": u.inputs, "output": u.output,
                 "dependencies": sorted(u.deps), "line": u.line} for u in selected]
