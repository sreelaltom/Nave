#!/bin/sh
# Check named arguments, record copies and the swapped argument check.
set -eu
nave=$PWD/build/nave
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cd "$tmp"
cat > shapes.nave <<'P'
export record Point
    x: Int
    y: Decimal
    label: Text
end
export unit Move
    point: Point
    by: Int
    out Point
    => Point(point, x: point.x + by)
end
P
cat > main.nave <<'P'
import "shapes.nave" as shapes

record Line
    from: shapes.Point
    points: List[shapes.Point]
    closed: Bool
end

unit Sub
    a: Int
    b: Int
    out Int
    => a - b
end

unit Down
    steps: Int
    sum: Int
    out Int
    if steps == 0
        => sum
    end
    => Down(sum: sum + steps, steps: steps - 1)
end

unit Main
    out List[Text]
    let p = shapes.Point(label: "a:b, (", y: 2, x: 1)
    let line = Line(closed: false, from: p, points: [p, shapes.Point(p, x: 7, label: "z")])
    let moved = Line(line, from: shapes.Move(by: 3, point: line.from), closed: size(line.points) == 2)
    let nested = Line(Line(moved, closed: false), from: shapes.Point(moved.from, y: toInt(moved.from.y) + 1))
    => [toText(Sub(b: 1, a: 10)), toText(Down(100000, sum: 0)), toText(Sub(Sub(9, b: 2), b: Down(1, sum: 1))), Show(p), Show(line.points[1]), Show(moved.from), toText(moved.closed), Show(nested.from), toText(nested.closed), Show(line.from)]
end

unit Show
    point: shapes.Point
    out Text
    => toText(point.x) + "/" + toText(point.y) + "/" + point.label
end
P
for backend in native c; do
    [ "$("$nave" run main.nave --backend "$backend")" = '[9, 5000050000, 5, 1/2/a:b, (, 7/2/z, 4/2/a:b, (, true, 4/3/a:b, (, false, 1/2/a:b, (]' ]
done
"$nave" context main.nave --unit shapes.Point --edit > context
grep -q '^main.nave:29 Main: let line = ' context
grep -q '^shapes.nave:10 Move: => Point(point, x: point.x + by)$' context

rejected() {
    message=$1
    { printf 'record Pay\n    hours: Int\n    rate: Int\n    note: Text\nend\nunit Sum\n    a: Int\n    b: Int\n    c: Int\n    out Int\n    => a + b + c\nend\n'
      printf 'unit Main\n    hours: Int\n    rate: Int\n    a: Int\n    b: Int\n    c: Int\n    out Int\n    let pay = Pay(hours, rate, "")\n    %s\n    => 1\nend\n' "$2"; } > bad.nave
    if "$nave" check bad.nave > /dev/null 2> err; then [ -z "$message" ] || { echo "accepted $2" >&2; exit 1; }
    else [ "$(cat err)" = "nave: bad.nave:21: $message" ] || { echo "$2: $(cat err)" >&2; exit 1; }; fi
}
pay='Pay(hours: Int, rate: Int, note: Text)'
sum='Sum(a: Int, b: Int, c: Int) out Int'
rejected "Pay is missing field rate, note: $pay" 'let x = Pay(hours: 1)'
rejected "Pay has no field hour: $pay" 'let x = Pay(hour: 1, rate: 2, note: "")'
rejected "field rate is given twice" 'let x = Pay(rate: 1, rate: 2, hours: 1, note: "")'
rejected '' 'let x = Pay(1, rate: 2, note: "")'
rejected '' 'let x = Pay(1, 2, note: "")'
rejected '' 'let x = Sum(1, c: 3, b: 2)'
rejected "Pay field hours expects Int, got Pay" 'let x = Pay(pay, 2, note: "")'
rejected "input a is given twice" 'let x = Sum(1, a: 2, c: 3)'
rejected "Sum is missing input c: $sum" 'let x = Sum(1, b: 2)'
rejected "name every argument after b: $sum" 'let x = Sum(1, b: 2, 3)'
rejected "name every argument after c: $sum" 'let x = Sum(c: 1, 2, 3)'
rejected "Sum expects 3 inputs, got 5: $sum" 'let x = Sum(1, 2, 3, 4, c: 3)'
rejected "Sum has no input d: $sum" 'let x = Sum(1, 2, d: 3)'
rejected "Sum input b expects Int, got Text" 'let x = Sum(1, b: "2", c: 3)'
rejected "Sum has no input d: $sum" 'let x = Sum(a: 1, b: 2, d: 3)'
rejected "Pay field rate expects Int, got Text" 'let x = Pay(pay, rate: "2")'
rejected "Pay has no field pay: $pay" 'let x = Pay(pay, pay: 2)'
rejected "field rate is given twice" 'let x = Pay(pay, rate: 2, rate: 2)'
rejected "Pay expects 3 fields, got 1: $pay" 'let x = Pay(pay)'
rejected "expected )" 'let x = size(a: 2)'
# Swapped names are an error, and naming the arguments confirms the order.
rejected "rate and hours look swapped, reorder them or name the arguments: $pay" 'let x = Pay(rate, hours, "")'
rejected "rate and hours look swapped, reorder them or name the arguments: $pay" 'let x = Pay(pay.rate, pay.hours, "")'
rejected "b and c and a look swapped, reorder them or name the arguments: $sum" 'let x = Sum(b, c, a)'
rejected "rate and hours look swapped, reorder them or name the arguments: $pay" 'let x = Pay(rate, hours, note: "")'
rejected "b and a look swapped, reorder them or name the arguments: $sum" 'let x = Sum(b, a, c: c)'
rejected '' 'let x = Pay(rate, rate: hours, note: "")'
rejected '' 'let x = Sum(b, b: a, c: c)'
rejected '' 'let x = Sum(c, b, c: a)'
rejected '' 'let x = Pay(hours: rate, rate: hours, note: "")'
rejected '' 'let x = Sum(b, a + 1, c)'
rejected '' 'let x = Sum(b, b, b)'
rejected '' 'let x = Sum(c, 1, 2)'
echo "Named field tests passed"
