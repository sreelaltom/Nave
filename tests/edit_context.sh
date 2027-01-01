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
rejected 'unknown unit Missing' --unit Missing --edit
echo "Edit context tests passed"
