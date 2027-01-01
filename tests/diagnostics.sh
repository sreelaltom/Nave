#!/bin/sh
# Check that mistakes are explained, and reported once for each unit.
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
    for message; do echo "nave: $message"; done > expected
    diff expected err
}
body() {
    { printf 'unit Main\n    out Int\n'; printf "$1"; printf '    => 1\nend\n'; } | reports "main.nave:3: $2"
}
body '    while true\n' 'there is no while, use for with RangeInt or a unit that calls itself'
body '    break\n' 'there is no break, use if, or return from a separate unit'
body '    return 1\n' 'use => to return a value'
body '    x = 1\n' 'use let for a new value or set to change a var'
body '    Main()\n' 'the result of this expression is not used, start the line with let, set or =>'
body '    let x = [1,\n        2]\n' 'missing ], a statement must fit on one line'
body '    let x = text.Trim("a")\n' 'unknown value text, import a file as text if it is a module'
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
reports 'main.nave:1: record Node cannot contain itself' <<'P'
record Node
    next: List[Node]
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
nave: app/main.nave:4: shapes.Q expects 1 field, got 0: shapes.Q(a: Int)
nave: app/shapes.nave:6: Q expects 1 field, got 0: Q(a: Int)
P
diff expected err
# Long lists are cut.
{ for i in $(seq 25); do printf 'unit U%s\n    out Int\n    => x\nend\n' "$i"; done; } > main.nave
if "$nave" check main.nave 2> err; then exit 1; fi
[ "$(wc -l < err)" = 21 ]
[ "$(tail -1 err)" = 'nave: 5 more errors' ]
echo "Diagnostics tests passed"
