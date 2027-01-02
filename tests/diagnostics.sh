#!/bin/sh
# Check that mistakes are explained, and that one check reports all of them once.
set -eu
nave=$PWD/build/nave
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cp -r std "$tmp/std"
cd "$tmp"
# The program comes from standard input. Arguments are the expected messages.
reports() {
    cat > main.nave
    if "$nave" check main.nave > /dev/null 2> err; then echo "accepted: $*" >&2; exit 1; fi
    for message; do echo "$message"; done > expected
    grep -v '^[ +-]' err | diff expected -
}
body() {
    { printf 'unit Main\n    out Int\n'; printf "$1"; printf '    => 1\nend\n'; } | reports "main.nave:3: $2"
}
body '    repeat\n' 'use while and a condition, or for over a list'
body '    break\n' 'there is no break, use if, or return from a separate unit'
printf 'unit Main\n    out Int\n    return 1\n    => 1\nend\n' | reports 'main.nave:3: use => to return a value' 'main.nave:4: unreachable statement'
body '    x = 1\n' 'use let for a new value or set to change a var'
body '    Main()\n' 'the result of this expression is not used, start the line with let, set or =>'
body '    let x = [1,\n        2]\n' 'missing ], a statement must fit on one line'
printf 'unit Main\n    out Text\n    => text.Trim("a")\nend\n' | reports 'main.nave:1: text is not imported'
grep -qx '+import "std/text.nave" as text' err
reports 'main.nave:5: use else if instead of elif' <<'P'
unit Main
    out Int
    if true
        => 1
    elif false
        => 2
    end
    => 3
end
P
reports 'main.nave:3: this block seems to have no end, so unit Main is not closed' <<'P'
unit Main
    out Int
    if true
        => 1
    => 2
end
P
reports 'main.nave:1: unit A has no end' <<'P'
unit A
    out Int
    => 1
unit Main
    out Int
    => A()
end
P
reports 'main.nave:5: expected unit or record Name, check for an extra end above' <<'P'
unit Main
    out Int
    let x = 1
    end
    => x
end
P
reports 'main.nave:1: unit Main needs an out line with its output type after its inputs' <<'P'
unit Main
    a: Int
    => a
end
P
reports 'main.nave:1: record Node cannot contain itself, use a field of type List[Node]' <<'P'
record Node
    next: Node
end
unit Main
    out Int
    => 1
end
P
# Each unit reports its own first mistake, and contracts are shown.
reports 'main.nave:7: P expects 2 fields, got 1: P(a: Int, b: Text)' \
    'main.nave:12: P field b expects Text, got Int' \
    'main.nave:17: unknown field c, P has a, b' \
    'main.nave:21: A expects 0 inputs, got 1: A() out P' \
    'main.nave:25: C input p expects P, got Int' <<'P'
record P
    a: Int
    b: Text
end
unit A
    out P
    => P(1)
end
unit B
    out P
    let x = 1
    => P(x, 2)
end
unit C
    p: P
    out Int
    => p.c
end
unit D
    out P
    => A(1)
end
unit Main
    out Int
    => C(3)
end
P
# A mistake in a declaration is not repeated where it is used.
reports 'main.nave:2: unknown type Money' 'main.nave:6: unknown type Money' <<'P'
record Price
    amount: Money
end
unit Cost
    price: Price
    tax: Money
    out Int
    => price.amount
end
unit Main
    out Int
    => Cost(Price(1), 2)
end
P
reports 'main.nave:1: cannot read module missing.nave' 'main.nave:13: unknown value y' <<'P'
import "missing.nave" as gone
unit A
    out gone.Type
    => gone.Make(1)
end
unit B
    out Int
    let a = gone.Make(1)
    => a
end
unit Main
    out Int
    => y
end
P
# Names and paths appear as the file with the mistake would write them.
mkdir app
printf 'export record Q\n    a: Int\nend\nunit Bad\n    out Q\n    => Q()\nend\n' > app/shapes.nave
printf 'import "shapes.nave" as shapes\nunit Main\n    out Int\n    => shapes.Q().a\nend\n' > app/main.nave
if "$nave" check app/main.nave 2> err; then exit 1; fi
cat > expected <<'P'
app/main.nave:4: shapes.Q expects 1 field, got 0: shapes.Q(a: Int)
     => shapes.Q().a
app/shapes.nave:6: Q expects 1 field, got 0: Q(a: Int)
     => Q()
P
diff expected err
# Long lists are cut.
{ for i in $(seq 25); do printf 'unit U%s\n    out Int\n    => x\nend\n' "$i"; done; } > main.nave
if "$nave" check main.nave 2> err; then exit 1; fi
[ "$(wc -l < err)" = 41 ]
[ "$(tail -1 err)" = '5 more' ]
# One check shows every mistake, and no consequences of them.
reports 'main.nave:2: unknown type int' \
    'main.nave:12: F uses clock' \
    'main.nave:13: types are inferred' \
    'main.nave:14: use let for a new value or set to change a var' \
    'main.nave:16: use set total = total + x' \
    'main.nave:17: for takes one name, use RangeInt from std/collections.nave for positions' \
    'main.nave:19: unknown unit len' \
    'main.nave:21: unexpected token =' \
    'main.nave:22: unknown value nope' \
    'main.nave:26: expected numeric operands or Text + Text, got Int and Text, use toText for a number' \
    'main.nave:30: use => to return a value' \
    'main.nave:36: unreachable statement' <<'P'
record P
    a: int
    b: Int
end
unit F
    # Milliseconds
    uses clock
    out Int
    from "nave" call unix_milliseconds
end
unit Main
    out Int
    let x: Int = 1
    y = 2
    var total = 0
    total += x
    for i, v in [1, 2]
        set total = total + i
        let bad = len("abc")
    end
    if total = 3
        let q = nope + 1
        let r = nope + 2
    end
    while total < 3
        set total = total + "x"
    end
    let k = F()
    let m = F()
    return total
end
unit G
    out Int
    let a = 1
    => a
    let b = 2
end
P
# Hints for what other languages write differently. Each line is a statement, its message and its correction.
while IFS='|' read -r statement message correct; do
    printf 'record P\n    a: Int\nend\nunit Main\n    out Int\n    var l = [1]\n    var p = P(1)\n    %s\n    => 1\nend\n' "$statement" > main.nave
    if "$nave" check main.nave 2> err; then echo "accepted: $statement" >&2; exit 1; fi
    { echo "main.nave:8: $message"
      if [ -n "$correct" ]; then printf -- '-    %s\n+    %s\n' "$statement" "$correct"; else printf '     %s\n' "$statement"; fi; } | diff - err
done <<'P'
let x = 1;|unexpected character ;|let x = 1
let x = true && false|unexpected character &|let x = true and false
let x = !true|unexpected token !|let x = not true
let x = 1 !== 2|unexpected token =|let x = 1 != 2
let x = 'a'|unexpected character '|let x = "a"
let x = P{a: 1}|unexpected character {, create a record with Name(field: value) or a map with Map[Text, Int]("a": 1)
let x = null|unknown value null, there is no null, use a record with present and value, such as core.MaybeInt
let x = l.size|use size(value) for the length of a Text, List or Map|let x = size(l)
let x = 2 ** 3|unexpected token *, use PowInt from std/math.nave for powers
let x = 5 // 2|unexpected token /|let x = 5 / 2
let x = l[0:1]|there are no slices, use Slice from std/collections.nave, or from std/text.nave for a Text
let x = 1 < 2 < 3|unexpected token <, comparisons do not chain, join two with and
let x = l == l|cannot compare List[Int] and List[Int], compare their fields or elements
let x = 1 +|expected expression after +, a statement must fit on one line
set l[0] = 2|an element cannot be changed, use set l = put(l, key, value) for a map, or build a new list with append
set p.a = 2|a field cannot be changed|set p = P(p, a: 2)
// note|a comment starts with #|# note
let x = {"a": 1, "b": 2}|unexpected character {|let x = Map[Text, Int]("a": 1, "b": 2)
let x = 1 in Map[Int, Int]()|unexpected token in|let x = has(Map[Int, Int](), 1)
append l 5|append gives a new list|set l = append(l, 5)
let x = 5.5 // 2|unexpected token /, use Floor from std/math.nave around a / b
let x = toFloat(l[0]) / 2|unknown unit toFloat|let x = (l[0] * 1.0) / 2
let x = float(1 + 2)|unknown unit float, use ParseDecimal from std/text.nave
l.add(2)|the result of this expression is not used|set l = append(l, 2)
set l = l + [2]|lists are not joined with +|set l = append(l, 2)
let x = size(l + [2])|expected numeric operands or Text + Text, got List[Int] and List[Int]|let x = size(append(l, 2))
let x = Map[Text, Int]("a": 1).get("a")|a map has no fields or methods|let x = Map[Text, Int]("a": 1)["a"]
let x = "a,b".split(",")|Text has no fields or methods|let x = splitText("a,b", ",")
let x = ", ".join(["a"])|Text has no fields or methods|let x = joinText(["a"], ", ")
let x = l.total()|List[Int] has no fields or methods, call a unit such as Name(value)
p.a += 1|a field cannot be changed|set p = P(p, a: p.a + 1)
l[0] = 1|an element cannot be changed, use put for a map, or build a new list with append
P
reports 'main.nave:1: write only the name here, then a line for each input and one for out' <<'P'
unit Main(a: Int) -> Int
    => 1
end
P
grep -qx '+    out Int' err
reports 'main.nave:1: expected unit or record Name' 'main.nave:2: use => to return a value' <<'P'
def Main(a: str, b: List[int]) -> str:
    return a
end
P
reports 'main.nave:1: expected unit or record Name, use unit instead of func' <<'P'
func Main
    => 1
end
P
# The first value shows the type of an empty list or map. A line that depends on
# another mistake cannot be checked, so it has no correction.
cat > main.nave <<'P'
unit Main
    names: List<str>
    out Text
    counts = {}
    parts = []
    for name in names
        counts[name] = 1
        parts.append(name.upper())
        parts.push("x")
    end
    return ", ".join(parts)
end
P
if "$nave" check main.nave 2> err; then exit 1; fi
cat > expected <<'P'
main.nave:2: unknown type List<str>
-    names: List<str>
+    names: List[Text]
main.nave:4: use let for a new value or set to change a var
-    counts = {}
+    var counts = Map[Text, Int]()
main.nave:5: use let for a new value or set to change a var
-    parts = []
+    var parts = List[Text]()
main.nave:7: an element cannot be changed
-        counts[name] = 1
+        set counts = put(counts, name, 1)
main.nave:8: the result of this expression is not used, start the line with let, set or =>
         parts.append(name.upper())
main.nave:9: the result of this expression is not used
-        parts.push("x")
+        set parts = append(parts, "x")
main.nave:11: use => to return a value
-    return ", ".join(parts)
+    => joinText(parts, ", ")
P
diff expected err
# Deep nesting is refused instead of exhausting the compiler's stack.
deep() { printf 'unit Main\n    out Int\n    => %s1%s\nend\n' "$(printf "%0$1d" 0 | tr 0 '(')" "$(printf "%0$1d" 0 | tr 0 ')')"; }
deep 150 > main.nave
"$nave" check main.nave > /dev/null
deep 50000 | reports 'main.nave:3: this expression is nested too deeply, name parts of it with let'
awk 'BEGIN { print "unit Main\n    out Int"; for (i=0;i<5000;++i) print "    if true"; for (i=0;i<5000;++i) print "    end"; print "    => 1\nend" }' > main.nave
if "$nave" check main.nave 2> err; then exit 1; fi
grep -q 'blocks are nested too deeply, move some into another unit' err
# Encodings.
printf '\357\273\277unit Main\n    out Text\n    => "bom"\nend\n' > main.nave
[ "$("$nave" run main.nave)" = bom ]
printf 'unit Main\n    out Text\n    => "\377"\nend\n' | reports 'main.nave:3: this line is not valid UTF-8, save the file as UTF-8'
# A failure in a unit whose output is a record with a mistake.
reports "main.nave:3: unknown type return List" << 'P'
record Names
    ok: Bool
    value: return List
    error: Text
end
unit Main
    out Names
    => fail "none"
end
P
# The ends of the ranges of both number types.
printf 'unit Main\n    out List[Text]\n    => [toText(-9223372036854775808), toText(5e-324), toText(1.7976931348623157e308), toText(0e-999)]\nend\n' > main.nave
for backend in native c; do [ "$("$nave" run main.nave --backend $backend)" = '[-9223372036854775808, 5e-324, 1.7976931348623157e+308, 0]' ]; done
printf 'unit Main\n    out Decimal\n    => 1e-999\nend\n' | reports 'main.nave:3: decimal outside Decimal range'
printf 'unit Main\n    out Int\n    => 9223372036854775808\nend\n' | reports 'main.nave:3: integer outside Int range'
echo "Diagnostics tests passed"
