#!/bin/sh
# Division, list append, splitting and conversions on both backends.
set -eu
nave=./build/nave
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
# value TYPE EXPRESSION EXPECTED
value() {
    printf 'unit Main\n    out %s\n    => %s\nend\n' "$1" "$2" > "$tmp/main.nave"
    for backend in native c; do
        actual=$("$nave" run "$tmp/main.nave" --backend "$backend")
        [ "$actual" = "$3" ] || { echo "$backend: $2 gave $actual, expected $3" >&2; exit 1; }
    done
}
# fails EXPRESSION MESSAGE: an Int expression that stops at run time
fails() {
    printf 'unit Main\n    out Int\n    let unused = %s\n    => 0\nend\n' "$1" > "$tmp/main.nave"
    for backend in native c; do
        status=0
        "$nave" run "$tmp/main.nave" --backend "$backend" > "$tmp/out" 2> "$tmp/err" || status=$?
        [ "$status" = 1 ] && [ ! -s "$tmp/out" ]
        [ "$(cat "$tmp/err")" = "nave:$tmp/main.nave:3: $2" ]
    done
}
# rejected EXPRESSION MESSAGE: a compile-time error
rejected() {
    printf 'unit Main\n    out Int\n    let x = %s\n    => 0\nend\n' "$1" > "$tmp/main.nave"
    if "$nave" check "$tmp/main.nave" > /dev/null 2> "$tmp/err"; then exit 1; fi
    grep -q "$2" "$tmp/err"
}
value 'List[Int]' '[7 / 2, -7 / 2, 7 / -2, 7 % 3, -7 % 3, 7 % -3, 20 / 2 * 3 % 7]' '[3, -3, -3, 1, -1, 1, 2]'
value 'List[Int]' '[(-9223372036854775807 - 1) / -1, (-9223372036854775807 - 1) % -1]' '[-9223372036854775808, 0]'
value 'List[Decimal]' '[7 / 2.0, 1.0 / 4, 1.0 / 0, -1.0 / 0]' '[3.5, 0.25, inf, -inf]'
value 'List[Int]' '[toInt(2.9), toInt(-2.9), toInt(-9223372036854775808.0)]' '[2, -2, -9223372036854775808]'
value 'List[Text]' '[toText(-5), toText(0.5), toText(true), toText("x"), toText(2, 2), toText(-1.25, 0)]' '[-5, 0.5, true, x, 2.00, -1]'
value Int 'size(toText(1e308, 100))' 410
value 'List[Text]' 'splitText("a,é,,", ",")' '[a, é, , ]'
value 'List[Text]' 'splitText("hé€", "")' '[h, é, €]'
value 'List[Int]' '[size(splitText("", "")), size(splitText("", ",")), size(splitText("aaa", "aa"))]' '[0, 1, 2]'
value 'List[Decimal]' 'append(List[Decimal](), 2)' '[2]'
fails '1 / 0' 'division by zero'
fails '1 % 0' 'division by zero'
fails 'toInt(9223372036854775808.0)' 'Decimal outside Int range'
fails 'toInt(0.0 / 0.0)' 'Decimal outside Int range'
fails 'toText(1.5, -1)' 'decimal places must be 0 to 100'
fails 'toText(1.5, 101)' 'decimal places must be 0 to 100'
rejected '1.5 % 2' '% requires Int operands'
rejected '"a" / 2' 'expected numeric operands'
rejected 'append([1], "a")' 'append expects Int, got Text'
rejected 'append(1, 2)' 'append requires a List and a value'
rejected 'splitText("a", 1)' 'splitText requires Text and Text'
rejected 'toInt(1)' 'toInt requires a Decimal'
rejected 'toText([1])' 'toText requires'
# Lists that share a buffer stay independent.
cat > "$tmp/main.nave" <<'PROGRAM'
unit Main
    out List[List[Int]]
    var grown = [1]
    for n in [2, 3, 4, 5, 6]
        set grown = append(grown, n)
    end
    let left = append(grown, 7)
    let right = append(grown, 8)
    => [grown, left, right, append(left, 9)]
end
PROGRAM
for backend in native c; do
    [ "$("$nave" run "$tmp/main.nave" --backend "$backend")" = \
      '[[1, 2, 3, 4, 5, 6], [1, 2, 3, 4, 5, 6, 7], [1, 2, 3, 4, 5, 6, 8], [1, 2, 3, 4, 5, 6, 7, 9]]' ]
done
echo "Operation tests passed"
