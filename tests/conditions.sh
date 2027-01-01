#!/bin/sh
# and, or, else if and optional else on both backends.
set -eu
nave=./build/nave
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
both() {
    for backend in native c; do
        actual=$("$nave" run "$tmp/main.nave" --backend "$backend")
        [ "$actual" = "$1" ] || { echo "$backend gave $actual, expected $1" >&2; exit 1; }
    done
}
rejected() {
    if "$nave" check "$tmp/main.nave" > /dev/null 2> "$tmp/err"; then exit 1; fi
    grep -q "$1" "$tmp/err"
}
cat > "$tmp/main.nave" <<'PROGRAM'
unit Stop
    out Bool
    => 1 / 0 == 0
end
unit Truth
    a: Bool
    b: Bool
    out List[Bool]
    => [a and b, a or b, not a and b, not (a and b), a or b and false, (a or b) and false]
end
unit InRange
    n: Int
    out Bool
    => n >= 0 and n < 10
end
unit Grade
    score: Int
    out Text
    if score >= 90
        => "A"
    else if score >= 80
        => "B"
    else   if score >= 70 and score != 75
        => "C"
    else
        => "D"
    end
end
unit Sign
    n: Int
    out Int
    var result = 0
    if n > 0
        set result = 1
    else if n < 0
        set result = -1
    end
    => result
end
unit Early
    n: Int
    out Text
    if n == 0
        => "zero"
    end
    for x in [1, 2, 3]
        if x == n
            => "small"
        end
    end
    => "other"
end
record Result
    truth: List[List[Bool]]
    short: List[Bool]
    folded: List[Bool]
    ranges: List[Bool]
    grades: List[Text]
    signs: List[Int]
    early: List[Text]
end
unit Main
    out Result
    let f = false
    let t = true
    => Result([Truth(t, t), Truth(t, f), Truth(f, t), Truth(f, f)], [f and Stop(), t or Stop(), f and Stop() or t], [(t and true) == true, (f or 1 == 1) == false, true and 2 > 3 or false], [InRange(-1), InRange(0), InRange(9), InRange(10)], [Grade(95), Grade(80), Grade(70), Grade(75), Grade(1)], [Sign(5), Sign(-5), Sign(0)], [Early(0), Early(2), Early(9)])
end
PROGRAM
both '{truth: [[true, true, false, false, true, false], [false, true, false, true, true, false], [false, true, true, true, false, false], [false, false, false, true, false, false]], short: [false, true, true], folded: [true, false, false], ranges: [false, true, true, false], grades: [A, B, C, D, D], signs: [1, -1, 0], early: [zero, small, other]}'
# The right operand still runs when it is needed.
printf 'unit Main\n    out Bool\n    let unused = true and 1 / 0 == 0\n    => true\nend\n' > "$tmp/main.nave"
for backend in native c; do
    if "$nave" run "$tmp/main.nave" --backend "$backend" > /dev/null 2> "$tmp/err"; then exit 1; fi
    grep -q 'division by zero' "$tmp/err"
done
printf 'unit Main\n    out Bool\n    => 1 and true\nend\n' > "$tmp/main.nave"
rejected 'and requires Bool operands'
printf 'unit Main\n    out Bool\n    => true or 1\nend\n' > "$tmp/main.nave"
rejected 'or requires Bool operands'
printf 'unit Main\n    out Int\n    if true\n        => 1\n    end\nend\n' > "$tmp/main.nave"
rejected 'does not return on every path'
printf 'unit Main\n    out Int\n    if true\n        => 1\n    else if false\n        => 2\n    end\nend\n' > "$tmp/main.nave"
rejected 'does not return on every path'
printf 'unit Main\n    out Int\n    if true\n        => 1\n    else maybe\n        => 2\n    end\nend\n' > "$tmp/main.nave"
rejected 'main.nave:5: expected else or else if condition'
printf 'unit Main\n    out Int\n    if true\n        => 1\n    else\n        => 2\n    else\n        => 3\n    end\nend\n' > "$tmp/main.nave"
rejected 'main.nave:7: the if already has an else'
printf 'unit Main\n    out Int\n    let and = 1\n    => 1\nend\n' > "$tmp/main.nave"
rejected 'reserved name and'
echo "Condition tests passed"
