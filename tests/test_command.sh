#!/bin/sh
# nave test runs the tests in a program, each in its own process, and skips those
# that passed when nothing they depend on has changed.
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
nave=${NAVE:-"$root/build/nave"}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
ln -s "$root/std" std
mkdir -m 700 cache
export NAVE_CACHE="$tmp/cache"
shows() { printf '%s\n' "$@" | diff - actual; }
run() { "$nave" test main.nave "$@" > actual 2>&1 || echo "status $?" >> actual; }
cat > main.nave <<'P'
import "std/math.nave" as math
import "std/io.nave" as io
import "std/text.nave" as text
import "shop.nave" as shop
record Pair
    a: Int
    b: List[Text]
end
unit Mean
    values: List[Int]
    out Decimal
    var total = 0
    for v in values
        set total = total + v
    end
    => total * 1.0 / size(values)
end
unit Doubled
    values: List[Int]
    out List[Int]
    var out_values = List[Int]()
    for v in values
        set out_values = append(out_values, v * 2)
    end
    => out_values
end
unit Main
    out Int
    => 1
end
test "mean of a few"
    Mean([1, 2]) == 1.5
    Mean([1, 2]) == 2
end
test "lists"
    Doubled([1, 2]) == [2, 4]
    Doubled([]) == []
    Doubled([3]) == [6, 1]
end
test "records"
    let p = Pair(1, ["x"])
    p == Pair(1, ["x"])
    p != Pair(1, ["y"])
    Pair(2, ["x"]) == p
end
test "loops and conditions"
    for x in [1, 2, 3]
        x < 3 or x == 3
        x < 3
    end
end
test "with try"
    let n = try text.ParseInt("12")
    n == 12
    let m = try text.ParseInt("1x")
    m == 1
end
test "stops"
    Doubled([1])[4] == 2
end
test "prints"
    do io.WriteLine("hello")
    1 == 1
    text.Contains("a \"b\" c", "z")
end
test "fine"
    shop.Tax(100) == 110
end
test "good"
    1 + 1 == 2
    not (1 > 2)
    "a" + "b" == "ab"
end
test "never"
    while true
        1 == 1
    end
end
P
cat > shop.nave <<'P'
export unit Tax
    price: Int
    out Int
    => price + price / 10
end
test "private"
    Tax(0) == 0
end
P
"$nave" check main.nave > /dev/null
[ "$("$nave" run main.nave)" = 1 ]
for backend in native c; do
    run --backend $backend
    diff - actual <<'P'
main.nave:33: Mean([1, 2]) is 1.5, not 2
main.nave:38: Doubled([3]) is [6], not [6,1]
main.nave:44: Pair(2, ["x"]) is {"a":2,"b":["x"]}, not {"a":1,"b":["x"]}
main.nave:49: x < 3 is false, x is 3
main.nave:55: text.ParseInt("1x") failed: not a whole number: 1x
main.nave:58: test "stops" stopped
nave:main.nave:59: list index out of bounds
main.nave:64: text.Contains("a \"b\" c", "z") is false
hello
main.nave:74: test "never" took longer than 10 seconds
8 of 11 tests failed
status 1
P
done

# Only tests that a change can affect run again.
sed -i '/^test "never"/,$d' main.nave
run good
shows 'OK, 1 unchanged'
run good --all
shows 'OK, 1 test'
run Tax
shows 'OK, 2 unchanged'
run Nothing
shows 'nave: main.nave: no test has this in its name or calls it' 'status 1'
sed -i 's/price + price \/ 10/price + 10 * price \/ 100/' shop.nave
run Tax good
shows 'OK, 2 tests, 1 unchanged'
printf '# A comment changes nothing.\n' | cat - shop.nave > new.nave
mv new.nave shop.nave
run Tax good
shows 'OK, 3 unchanged'
sed -i 's/price + 10/price + 20/' shop.nave
run Tax
shows 'main.nave:67: shop.Tax(100) is 120, not 110' '1 of 2 tests failed' 'status 1'
run Tax
shows 'main.nave:67: shop.Tax(100) is 120, not 110' '1 of 1 test failed' 'status 1'

# A change and its tests in one command.
"$nave" edit main.nave --test > actual 2>&1 <<'P' || echo "status $?" >> actual
test "mean of a few"
-    Mean([1, 2]) == 2
+    Mean([1, 3]) == 2
test "lists"
-    Doubled([3]) == [6, 1]
test "records"
-    Pair(2, ["x"]) == p
test "loops and conditions"
-        x < 3
test "with try"
-    m == 1
-    let m = try text.ParseInt("1x")
unit shop.nave::Tax
-    => price + 20 * price / 100
+    => price + 10 * price / 100
test "negative"
    Mean([-1]) == -1
end
delete "stops"
delete "prints"
P
shows 'nave: main.nave: these lines do not follow each other in "with try", start at: m == 1' 'status 1'
"$nave" edit main.nave --test > actual 2>&1 <<'P' || echo "status $?" >> actual
test "mean of a few"
-    Mean([1, 2]) == 2
+    Mean([1, 3]) == 2
test "lists"
-    Doubled([3]) == [6, 1]
test "records"
-    Pair(2, ["x"]) == p
test "loops and conditions"
-        x < 3
unit Mean
    values: List[Int]
    out Decimal
    var total = 0
    for v in values
        set total = totl + v
    end
    => total * 1.0 / size(values)
end
test "with try"
-    let m = try text.ParseInt("1x")
-    m == 1
test "negative"
    Mean([-1]) == -1
end
unit shop.nave::Tax
-    => price + 20 * price / 100
+    => price + 10 * price / 100
delete "stops"
delete test "prints"
P
shows 'added test "negative" to main.nave' 'main.nave:14: unknown value totl' '-        set total = totl + v' '+        set total = total + v' 'status 1'
printf 'unit Main\n-    => 1\n+    => 2\n' | "$nave" edit main.nave --fix --test > actual 2>&1
shows 'fixed main.nave:14: unknown value totl' '-        set total = totl + v' '+        set total = total + v' 'OK, 6 tests, 3 unchanged'
"$nave" context main.nave shop.Tax > actual
grep -q '^test "fine"$' actual
! grep -q 'nave_test' actual

# Tests that reach outside the program always run.
cat > main.nave <<'P'
import "std/fs.nave" as fs
unit Main
    out Int
    => 1
end
test "files"
    do try fs.Write("a.txt", "one")
    let text = try fs.Read("a.txt")
    text == "one"
end
P
run
shows 'OK, 1 test'
run
shows 'OK, 1 test'

# Mistakes in tests are found by check as well.
wrong() {
    { printf 'unit Main\n    out Int\n    => 1\nend\ntest "a"\n'; cat; } > main.nave
    if "$nave" check main.nave > actual 2>&1; then echo "accepted: $1" >&2; exit 1; fi
    shows "$@"
}
printf '    Main() == "a"\nend\n' | wrong 'main.nave:6: cannot compare Int and Text' '     Main() == "a"'
printf '    Mainn() == 1\nend\n' | wrong 'main.nave:6: unknown unit Mainn' '-    Mainn() == 1' '+    Main() == 1'
printf '    Main()\nend\n' | wrong 'main.nave:6: a line of a test must be true or false, this is Int' '     Main()'
printf '    => 1\nend\n' | wrong 'main.nave:6: a test returns nothing, write a line that must be true, such as Total(2) == 10' '     => 1'
printf '    [1] == ["a"]\nend\n' | wrong 'main.nave:6: cannot compare List[Int] and List[Text]' '     [1] == ["a"]'
printf 'end\n' | wrong 'main.nave:5: test "a" has no line that must be true' ' test "a"'
printf '    1 == 1\nend\ntest "a"\n    1 == 1\nend\n' | wrong 'main.nave:8: duplicate test "a"' ' test "a"'
printf '    x = 1\n    x == 1\nend\n' | wrong 'main.nave:6: use let for a new value or set to change a var' '-    x = 1' '+    let x = 1'
printf 'unit Main\n    out Int\n    => 1\nend\n' > main.nave
run
shows 'no tests, write some as test "name" with lines that must be true and end' 'status 1'
echo "Test runner tests passed"
