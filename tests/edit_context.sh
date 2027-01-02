#!/bin/sh
set -eu
nave=./build/nave
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cat > "$tmp/shop.nave" <<'PROGRAM'
import "tax.nave" as tax

# A product for sale.
export record Item
    price: Decimal
    tags: List[Tag]
end

export record Tag
    name: Text
end

# Unrelated note.

# Adds tax.
# Never negative.
export unit Total
    item: Item
    count: Int
    out Decimal
    => Base(item) * count + tax.Rate("Total(", count)
end

unit Base
    item: Item
    out Decimal
    => item.price
end

unit Unrelated
    out Text
    => "Total(1)"
end
PROGRAM
cat > "$tmp/tax.nave" <<'PROGRAM'
# Returns a rate.
export unit Rate
    name: Text
    count: Int
    out Decimal
    => 0.5
end
PROGRAM
cat > "$tmp/main.nave" <<'PROGRAM'
import "shop.nave" as shop

unit Main
    out Decimal
    let item = shop.Item(2, [shop.Tag("a")])
    => shop.Total(item, 2) + shop.Total(item, 1) # both
end
PROGRAM
cat > "$tmp/expected" <<'EXPECTED'
# edit shop.nave:17
# imports tax=tax.nave
# Adds tax.
# Never negative.
export unit Total
    item: Item
    count: Int
    out Decimal
    => Base(item) * count + tax.Rate("Total(", count)
end

# uses
Base(item: Item) out Decimal
# Returns a rate.
tax.Rate(name: Text, count: Int) out Decimal

# types
# A product for sale.
export record Item
    price: Decimal
    tags: List[Tag]
end
export record Tag
    name: Text
end

# callers
main.nave:6 Main: => shop.Total(item, 2) + shop.Total(item, 1)
EXPECTED
"$nave" context "$tmp/main.nave" --unit shop.Total --edit > "$tmp/actual"
# The order of used units is not part of the format.
sort "$tmp/expected" > "$tmp/a"; sort "$tmp/actual" > "$tmp/b"; cmp "$tmp/a" "$tmp/b"
# Names are written as the unit's own file would write them.
"$nave" context "$tmp/main.nave" --unit Main --edit | grep -q '^shop.Total(item: shop.Item, count: Int) out Decimal$'
# A private unit in another file is selected by its displayed name.
"$nave" context "$tmp/main.nave" --unit shop.nave::Base --edit | grep -q '^shop.nave:21 Total: '
"$nave" context "$tmp/main.nave" --unit shop.Total --edit --json | grep -q '"callers":\[{"unit":"Main","location":"main.nave:6",'
rejected() {
    message=$1; shift
    if "$nave" context "$tmp/main.nave" "$@" > /dev/null 2> "$tmp/err"; then exit 1; fi
    grep -q -- "$message" "$tmp/err"
}
rejected '--edit requires --unit' --edit
rejected '--edit requires --unit' --unit Main --edit --deps
rejected 'unknown unit or record Missing' --unit Missing --edit
# A name that one imported file declares needs no path. main.nave does not import tax.nave.
"$nave" context "$tmp/main.nave" --unit Base --edit | grep -q '^shop.nave:21 Total: '
"$nave" context "$tmp/main.nave" --unit tax.Rate --edit | grep -q '^# edit tax.nave:2$'
rejected 'unknown unit or record other.Rate$' --unit other.Rate --edit
# A name in several files needs one. The overview lists units by file, without the standard library.
mkdir "$tmp/many" "$tmp/many/std"
for file in a b std/c; do printf 'export unit Same\n    value: Int\n    out Int\n    => value\nend\n' > "$tmp/many/$file.nave"; done
cat > "$tmp/many/main.nave" <<'PROGRAM'
import "a.nave" as a
import "b.nave" as b
import "std/c.nave" as c

unit Main
    out Int
    => a.Same(1) + b.Same(2) + c.Same(3)
end
PROGRAM
if "$nave" context "$tmp/many/main.nave" --unit Same --edit 2> "$tmp/err"; then exit 1; fi
grep -q 'unknown unit or record Same, use a.nave::Same or b.nave::Same or std/c.nave::Same$' "$tmp/err"
"$nave" context "$tmp/many/main.nave" > "$tmp/actual"
cat > "$tmp/expected" <<'EXPECTED'
# main.nave
Main() out Int

# a.nave
Same(value: Int) out Int

# b.nave
Same(value: Int) out Int
EXPECTED
cmp "$tmp/expected" "$tmp/actual"
rejected '--also requires --edit' --unit Main --also "$tmp/tax.nave"

# A record shows its field types and every line that uses it.
cat > "$tmp/expected" <<'EXPECTED'
# edit shop.nave:4
# imports tax=tax.nave
# A product for sale.
export record Item
    price: Decimal
    tags: List[Tag]
end

# types
export record Tag
    name: Text
end

# created by
main.nave:5 Main: let item = shop.Item(2, [shop.Tag("a")])

# fields read by
shop.nave:27 Base: => item.price

# named by
shop.nave:18 Total: item: Item
shop.nave:25 Base: item: Item
EXPECTED
"$nave" context "$tmp/main.nave" --unit shop.Item --edit > "$tmp/actual"
diff "$tmp/expected" "$tmp/actual"
"$nave" context "$tmp/main.nave" --unit shop.Item --edit --json > "$tmp/json"
grep -q '^{"record":"Item","location":"shop.nave:4",' "$tmp/json"
grep -q '"read":\[{"unit":"shop.nave::Base","location":"shop.nave:27","source":"=> item.price"}\]' "$tmp/json"

# Another program that imports the file is mentioned, and searched on request.
mkdir "$tmp/other"
printf 'import "../shop.nave" as s\nunit Main\n    out Decimal\n    => s.Total(s.Item(1, [s.Tag("b")]), 1)\nend\n' > "$tmp/other/app.nave"
"$nave" context "$tmp/main.nave" --unit shop.Item --edit | tail -1 | grep -q 'other/app.nave$'
"$nave" context "$tmp/main.nave" --unit shop.Item --edit --also "$tmp/other/app.nave" > "$tmp/actual"
grep -q '^other/app.nave:4 Main: => s.Total' "$tmp/actual"
if grep -q 'also imported' "$tmp/actual"; then exit 1; fi
if "$nave" context "$tmp/main.nave" --unit shop.nave::Base --edit | grep -q 'also imported'; then exit 1; fi
rm -r "$tmp/other"

# Context stays available while a change is half done.
sed 's/^    price: Decimal/    name: Text\n    price: Decimal/' "$tmp/shop.nave" > "$tmp/changed"
mv "$tmp/changed" "$tmp/shop.nave"
"$nave" context "$tmp/main.nave" --unit shop.Item --edit > "$tmp/actual"
grep -q '^main.nave:5: shop.Item expects 3 fields, got 2: shop.Item(name: Text, price: Decimal, tags: List\[shop.Tag\])$' "$tmp/actual"
grep -q '^main.nave:5 Main: let item' "$tmp/actual"
"$nave" context "$tmp/main.nave" --unit shop.Total --edit > "$tmp/actual"
grep -q '^main.nave:6 Main: ' "$tmp/actual"
grep -q '^1 error in other code, listed by nave check$' "$tmp/actual"
# A unit that cannot be parsed still shows its source, error and dependencies.
sed 's/^    => Base(item) \* count.*/    while true\n    => Base(item)/' "$tmp/shop.nave" > "$tmp/changed"
mv "$tmp/changed" "$tmp/shop.nave"
"$nave" context "$tmp/main.nave" --unit shop.Total --edit > "$tmp/actual"
grep -q '^shop.nave:22: there is no while' "$tmp/actual"
grep -q '^    while true$' "$tmp/actual"
grep -q '^Base(item: Item) out Decimal$' "$tmp/actual"
echo "Edit context tests passed"
