#!/bin/sh
set -eu
nave=./build/nave
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

[ "$("$nave" run examples/collections.nave)" = "Hello, Alex!" ]
"$nave" build examples/collections.nave --backend c -o "$tmp/program"
[ "$("$tmp/program")" = "Hello, Alex!" ]

cat > "$tmp/nested.nave" <<'PROGRAM'
record Person
    name: Text
    scores: List[Int]
end

unit Names
    people: List[Person]
    out Text
    var result = ""
    for person in people
        set result = result + person.name + " "
    end
    => result
end

unit Main
    out Text
    let people = [Person("A#1", [1, 2]), Person("B", List[Int]())]
    if people[0].scores[1] == 2
        => Names(people) + "\"done\""
    else
        => "bad"
    end
end
PROGRAM
[ "$("$nave" run "$tmp/nested.nave")" = 'A#1 B "done"' ]

cat > "$tmp/list.nave" <<'PROGRAM'
unit Main
    out List[List[Decimal]]
    => [List[Decimal](1, 2.5), List[Decimal]()]
end
PROGRAM
[ "$("$nave" run "$tmp/list.nave")" = '[[1, 2.5], []]' ]

cat > "$tmp/record.nave" <<'PROGRAM'
record User
    name: Text
    age: Int
end
unit Main
    out User
    => User("Zoë", 24)
end
PROGRAM
[ "$("$nave" run "$tmp/record.nave")" = '{name: Zoë, age: 24}' ]

cat > "$tmp/text.nave" <<'PROGRAM'
unit Echo
    value: Text
    out Text
    => value + "!"
end
unit Main
    out Bool
    => Echo("hi") == "hi!"
end
PROGRAM
[ "$("$nave" run "$tmp/text.nave")" = true ]
[ "$("$nave" run "$tmp/text.nave" --entry Echo hello)" = 'hello!' ]

expect_error() {
    printf '%s\n' "$1" > "$tmp/bad.nave"
    if "$nave" check "$tmp/bad.nave" > "$tmp/error" 2>&1; then
        echo "Expected compiler error: $2" >&2; exit 1
    fi
    grep -q "$2" "$tmp/error"
}
expect_error 'unit Main
    out Text
    => "a" + 1
end' 'expected numeric operands or Text'
expect_error 'unit Main
    out Int
    let x = 1
    set x = 2
    => x
end' 'cannot set immutable'
expect_error 'unit Main
    out List[Int]
    => [1, true]
end' 'list expects Int'
expect_error 'record User
    name: Text
end
unit Main
    out Text
    => User("a").missing
end' 'unknown field'
expect_error 'record A
    next: A
end
unit Main
    out Int
    => 1
end' 'recursive value types'
expect_error 'unit Main
    out Int
    for x in 2
    end
    => 1
end' 'for requires a List'

cat > "$tmp/bounds.nave" <<'PROGRAM'
unit Main
    out Int
    => [1, 2][2]
end
PROGRAM
"$nave" check "$tmp/bounds.nave" >/dev/null
if "$nave" run "$tmp/bounds.nave" > "$tmp/error" 2>&1; then
    echo "Expected index bounds error" >&2; exit 1
fi
grep -q 'list index out of bounds' "$tmp/error"
"$nave" context examples/collections.nave --unit Main --deps --source --json > "$tmp/context"
grep -q '"record":"User"' "$tmp/context"
grep -q '"types":\["User"\]' "$tmp/context"
if [ "$(uname -s)" = Linux ] && [ "$(uname -m)" = x86_64 ] &&
   [ -e /lib64/ld-linux-x86-64.so.2 ]; then
    [ "$(CC=missing-compiler "$nave" run examples/collections.nave --backend native)" = "Hello, Alex!" ]
    [ "$(CC=missing-compiler "$nave" run "$tmp/nested.nave" --backend native)" = 'A#1 B "done"' ]
    [ "$(CC=missing-compiler "$nave" run "$tmp/list.nave" --backend native)" = '[[1, 2.5], []]' ]
    [ "$(CC=missing-compiler "$nave" run "$tmp/record.nave" --backend native)" = '{name: Zoë, age: 24}' ]
    [ "$(CC=missing-compiler "$nave" run "$tmp/text.nave" --backend native --entry Echo hello)" = 'hello!' ]
    [ "$(CC=missing-compiler "$nave" run "$tmp/text.nave" --backend native)" = true ]
    if "$nave" run "$tmp/bounds.nave" --backend native > "$tmp/error" 2>&1; then
        echo "Expected native bounds error" >&2; exit 1
    fi
    grep -q 'list index out of bounds' "$tmp/error"
fi
echo "v0.3 types and collections tests passed"

if [ "$(uname -s)" = Linux ] && [ "$(uname -m)" = x86_64 ] &&
   [ -e /lib64/ld-linux-x86-64.so.2 ]; then
    [ "$(CC=missing-compiler "$nave" run examples/order.nave --backend native)" = 63.5 ]
    [ "$(CC=missing-compiler "$nave" run examples/order.nave --backend native --entry Total 4.5 2)" = 9 ]
    cat > "$tmp/decimal.nave" <<'PROGRAM'
unit Mix
    a: Decimal
    b: Int
    out Decimal
    => -a * b + 0.25
end
unit Same
    a: Decimal
    out Bool
    => a == a
end
unit Main
    out Decimal
    => Mix(2.5, 3)
end
PROGRAM
    for value in 0 0.1 -2.75 1e20 inf nan; do
        direct=$("$nave" run "$tmp/decimal.nave" --backend native --entry Mix "$value" 3)
        via_c=$("$nave" run "$tmp/decimal.nave" --backend c --entry Mix "$value" 3)
        if [ "$value" = nan ]; then
            [ "${direct#-}" = nan ] && [ "${via_c#-}" = nan ]
        else
            [ "$direct" = "$via_c" ]
        fi
        direct=$("$nave" run "$tmp/decimal.nave" --backend native --entry Same "$value")
        via_c=$("$nave" run "$tmp/decimal.nave" --backend c --entry Same "$value")
        [ "$direct" = "$via_c" ]
    done
    [ "$("$nave" run "$tmp/decimal.nave" --backend native)" = -7.25 ]
    if "$nave" run "$tmp/decimal.nave" --backend native --entry Mix invalid 3; then
        echo "Expected invalid Decimal argument" >&2; exit 1
    fi
    echo "Direct Decimal backend tests passed"
fi

cat > "$tmp/size.nave" <<'PROGRAM'
unit Main
    out Int
    let names = ["Zoë", "李"]
    => size(names) + size(names[0]) + size(names[1])
end
PROGRAM
[ "$("$nave" run "$tmp/size.nave")" = 6 ]

if [ "$(uname -s)" = Linux ] && [ "$(uname -m)" = x86_64 ] &&
   [ -e /lib64/ld-linux-x86-64.so.2 ]; then
    for op in '==' '!=' '<' '<=' '>' '>='; do
        cat > "$tmp/compare.nave" <<PROGRAM
unit Main
    a: Decimal
    b: Decimal
    out Bool
    => a $op b
end
PROGRAM
        for pair in '1.5 2' '2 2' '3 -1' 'nan 2' '2 nan'; do
            # The pairs contain only fixed numeric test values.
            set -- $pair
            direct=$("$nave" run "$tmp/compare.nave" --backend native "$1" "$2")
            via_c=$("$nave" run "$tmp/compare.nave" --backend c "$1" "$2")
            [ "$direct" = "$via_c" ]
        done
    done
fi
