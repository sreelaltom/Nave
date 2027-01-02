#!/bin/sh
# nave edit changes declarations by name and then checks the program.
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
nave=${NAVE:-"$root/build/nave"}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
ln -s "$root/std" std
mkdir shop
cat > main.nave <<'P'
import "shop/pricing.nave" as pricing

# The price of all.
unit Sum
    prices: List[Int]
    out Int
    var total = 0
    for price in prices
        set total = total + pricing.Tax(price)
    end
    for price in prices
        set total = total + 0
    end
    => total
end

unit Main
    out Int
    => Sum([10, 20])
end
P
cat > shop/pricing.nave <<'P'
# Adds the tax.
export unit Tax
    price: Int
    out Int
    => price + price / 10
end

unit Sum
    out Int
    => 1
end
P
cp main.nave before.nave
cp shop/pricing.nave before-pricing.nave
back() { cp before.nave main.nave; cp before-pricing.nave shop/pricing.nave; }
edit() { "$nave" edit main.nave "$@" > actual 2>&1 || echo "status $?" >> actual; }
shows() { printf '%s\n' "$@" | diff - actual; }

# A whole unit in another file keeps its comment and its export.
edit <<'P'
unit Tax
    price: Int
    out Int
    => price * 2
end
P
shows OK
printf '# Adds the tax.\nexport unit Tax\n    price: Int\n    out Int\n    => price * 2\nend\n\nunit Sum\n    out Int\n    => 1\nend\n' | diff - shop/pricing.nave
diff before.nave main.nave
[ "$("$nave" run main.nave)" = 60 ]
back

# Lines to take out and put in, in several units at once, and a new unit after them.
edit <<'P'
unit main.nave::Sum
-    var total = 0
+    var total = 1
+    var count = 0
         set total = total + 0
-    end
+        set count = count + 1
+    end
+    set total = total + count
end
unit pricing.Tax
-=> price + price / 10
+let tax = Half(price)
+=> price + tax
# A half.
unit Half
    price: Int
    out Int
    => price / 2
end
P
shows 'added Half to shop/pricing.nave' OK
diff - main.nave <<'P'
import "shop/pricing.nave" as pricing

# The price of all.
unit Sum
    prices: List[Int]
    out Int
    var total = 1
    var count = 0
    for price in prices
        set total = total + pricing.Tax(price)
    end
    for price in prices
        set total = total + 0
        set count = count + 1
    end
    set total = total + count
    => total
end

unit Main
    out Int
    => Sum([10, 20])
end
P
printf '# Adds the tax.\nexport unit Tax\n    price: Int\n    out Int\n    let tax = Half(price)\n    => price + tax\nend\n\n# A half.\nunit Half\n    price: Int\n    out Int\n    => price / 2\nend\n\nunit Sum\n    out Int\n    => 1\nend\n' | diff - shop/pricing.nave
[ "$("$nave" run main.nave)" = 48 ]
back

# Mistakes that the change causes elsewhere are shown, and corrected with --fix.
edit <<'P'
import "std/math.nave" as math
# Adds more.
unit Tax
    price: Int
    rate: Int
    out Int
    => math.MaxInt(price, ratee)
end
P
shows 'main.nave:9: pricing.Tax expects 2 inputs, got 1: pricing.Tax(price: Int, rate: Int) out Int' '         set total = total + pricing.Tax(price)' \
    'shop/pricing.nave:8: unknown value ratee' '-    => math.MaxInt(price, ratee)' '+    => math.MaxInt(price, rate)' 'status 1'
[ "$(head -4 shop/pricing.nave)" = 'import "std/math.nave" as math

# Adds more.
export unit Tax' ]
edit --fix <<'P'
unit main.nave::Sum
-        set total = total + pricing.Tax(price)
+        set total = total + pricing.Tax(price, 3)
P
shows 'fixed shop/pricing.nave:8: unknown value ratee' '-    => math.MaxInt(price, ratee)' '+    => math.MaxInt(price, rate)' OK
back

# Units and their comments can be deleted.
edit <<'P'
delete pricing.nave::Sum
delete pricing.Sum
P
shows 'nave: main.nave: no file of this program is called pricing.nave' 'status 1'
diff before-pricing.nave shop/pricing.nave
edit <<'P'
delete pricing.Sum
P
shows OK
! grep -q Sum shop/pricing.nave
back

# Nothing is written when a part of the text cannot be used.
fails() {
    edit
    shows "nave: main.nave: $1" 'status 1'
    diff before.nave main.nave
    diff before-pricing.nave shop/pricing.nave
}
printf 'unit Sum\n-    => 1\n+    => 2\n' | fails 'Sum is in several files, use main.nave::Sum or shop/pricing.nave::Sum'
printf 'unit Main\n    out Int\n    => 2\nend\nunit Tax\n-    => 1\n+    => 2\n' | fails 'not in Tax: => 1'
printf 'unit main.Sum\n-    for price in prices\n+    for p in prices\n' | fails 'more than once in Sum, add the line before it: for price in prices'
printf 'unit Main\n+    let x = 1\n' | fails 'start the change of Main with a line that stands there, as -old or with a space before it'
printf 'unit Nothing\n-    => 1\n+    => 2\n' | fails 'unknown unit or record Nothing'
printf 'delete Nothing\n' | fails 'unknown unit or record Nothing'
printf 'unit Main\n    out Int\n    => 2\n' | fails 'Main has no end at the start of a line'
printf 'hello\n' | fails 'expected unit, record, test, import or delete: hello'
printf '' | fails 'nothing to change, give units, records or tests on standard input'
printf 'import "std/math.nave" as math\n' | fails 'write imports above the unit that needs them'

# Line ends stay, a broken unit can be replaced, and a missing file is made.
printf 'unit Main\r\n    out Int\r\n    if true\r\n    => 1\r\n\r\n# Next.\r\nunit Two\r\n    out Int\r\n    => 2\r\nend\r\n' > main.nave
printf 'unit Main\n    out Int\n    => Two()\nend\n' | "$nave" edit main.nave > actual
shows OK
printf 'unit Main\r\n    out Int\r\n    => Two()\r\nend\r\n\r\n# Next.\r\nunit Two\r\n    out Int\r\n    => 2\r\nend\r\n' | cmp - main.nave
printf 'unit Main\n    out Int\n    => 7\nend\n' | "$nave" edit new.nave > actual
shows OK
[ "$("$nave" run new.nave)" = 7 ]
echo "Edit tests passed"
