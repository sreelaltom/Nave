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
# Units with one name and source are shown together. The overview lists units by file, without the standard library.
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
cat > "$tmp/expected" <<'EXPECTED'
# edit a.nave:1 b.nave:1 std/c.nave:1
export unit Same
    value: Int
    out Int
    => value
end

# callers
main.nave:7 Main: => a.Same(1) + b.Same(2) + c.Same(3)
EXPECTED
"$nave" context "$tmp/many/main.nave" Same --lines > "$tmp/actual"
diff "$tmp/expected" "$tmp/actual"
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

# Several names and fields in one command. Uses that differ in texts and numbers are
# shown once, with _ for the differences, and --source shows the units around them.
mkdir "$tmp/shops" "$tmp/shops/area"
cat > "$tmp/shops/model.nave" <<'PROGRAM'
export record Stock
    count: Int
    minimum: Int
    place: Text
end
export unit Available
    stock: Stock
    out Int
    => stock.count
end
PROGRAM
for shop in "north 10" "south 20" "west 20"; do
    set -- $shop
    cat > "$tmp/shops/area/$1.nave" <<PROGRAM
import "../model.nave" as model
# The $1.
export unit Low
    stock: model.Stock
    out Bool
    # Below "$1" nothing is sold.
    => stock.place == "$1\"" and model.Available(stock) - $2 < stock.minimum * 7
end
PROGRAM
done
cat > "$tmp/shops/main.nave" <<'PROGRAM'
import "area/north.nave" as north
import "area/south.nave" as south
import "area/west.nave" as west
import "model.nave" as model
unit Main
    out Bool
    let stock = model.Stock(1, 2, "west")
    let other = model.Stock(stock, minimum: 3)
    => north.Low(stock) or south.Low(other) or west.Low(stock)
end
PROGRAM
cat > "$tmp/expected" <<'EXPECTED'
# edit model.nave:6
export unit Available
    stock: Stock
    out Int
    => stock.count
end

# types
export record Stock
    count: Int
    minimum: Int
    place: Text
end

# callers
Low: => stock.place == _ and model.Available(stock) - _ < stock.minimum * 7
    area/north.nave:7 south.nave:7 west.nave:7

# edit model.nave:1
record Stock, field minimum: Int

# created by
main.nave:7 Main: let stock = model.Stock(1, 2, "west")
main.nave:8 Main: let other = model.Stock(stock, minimum: 3)

# fields read by
Low: => stock.place == _ and model.Available(stock) - _ < stock.minimum * 7
    area/north.nave:7 south.nave:7 west.nave:7
EXPECTED
"$nave" context "$tmp/shops/main.nave" Available Stock.minimum --lines > "$tmp/actual"
diff "$tmp/expected" "$tmp/actual"
"$nave" context "$tmp/shops/main.nave" --unit Available --edit > "$tmp/one"
head -17 "$tmp/expected" | diff - "$tmp/one"
"$nave" context "$tmp/shops/main.nave" model.Stock.count --lines | grep -q '^model.nave:9 Available: => stock.count$'
"$nave" context "$tmp/shops/main.nave" Available Stock.minimum --source > "$tmp/actual"
sed -n '/^# used in/,/^end/p' "$tmp/actual" > "$tmp/units"
cat > "$tmp/expected" <<'EXPECTED'
# used in
# area/north.nave:3 south.nave:3 west.nave:3
export unit Low
    stock: model.Stock
    out Bool
    # Below _ nothing is sold.
    => stock.place == _ and model.Available(stock) - _ < stock.minimum * 7
end
EXPECTED
sed -n '1,/^end/p' "$tmp/units" | diff "$tmp/expected" -
grep -q '^# also used in units shown above: Low$' "$tmp/actual"
fails() {
    message=$1; shift
    if "$nave" context "$tmp/shops/main.nave" "$@" > /dev/null 2> "$tmp/err"; then exit 1; fi
    grep -q -- "$message" "$tmp/err"
}
fails 'unknown field size, Stock has count, minimum, place$' Stock.size
# The units are the default when they are short. A wrong name does not hide the others.
"$nave" context "$tmp/shops/main.nave" Available Stock.minimum | cmp - "$tmp/actual"
if "$nave" context "$tmp/shops/main.nave" Available Nothing Stock.minimum > "$tmp/one" 2> "$tmp/err"; then exit 1; fi
cmp "$tmp/one" "$tmp/actual"
grep -q 'unknown unit or record Nothing$' "$tmp/err"
# A field needs no record when only one has it.
"$nave" context "$tmp/shops/main.nave" minimum | grep -q '^record Stock, field minimum: Int$'
fails 'unknown unit or record Nothing' Nothing
fails 'can only be combined' Stock --lines --source
fails 'can only be combined' Available Stock --json
fails 'name of one unit or record' Stock.count --json
# Long units are shown as lines, and a record with many uses only counts them.
{
    printf 'import "model.nave" as model\nrecord Other\n    minimum: Int\nend\n'
    for i in $(seq 14); do
        printf 'unit Use%s\n    stock: model.Stock\n    out Int\n' "$i"
        for j in $(seq "$i"); do printf '    let a%s = stock.minimum\n' "$j"; done
        for j in $(seq 60); do printf '    # Filler for a long unit.\n'; done
        printf '    => stock.count - a1\nend\n'
    done
    printf 'unit Main\n    out Int\n    => Use14(model.Stock(1, 2, "")) + Other(1).minimum\nend\n'
} > "$tmp/shops/long.nave"
"$nave" context "$tmp/shops/long.nave" Stock > "$tmp/actual"
grep -q '^minimum: 105 lines$' "$tmp/actual"
grep -q '^To see them, ask for a field, such as Stock.count.$' "$tmp/actual"
"$nave" context "$tmp/shops/long.nave" Stock.minimum > "$tmp/actual"
grep -q '^long.nave:8 Use1: let a1 = stock.minimum$' "$tmp/actual"
if grep -q Filler "$tmp/actual"; then echo "long units were shown" >&2; exit 1; fi
"$nave" context "$tmp/shops/long.nave" Stock.minimum --source | grep -q Filler
if "$nave" context "$tmp/shops/long.nave" minimum 2> "$tmp/err"; then exit 1; fi
grep -q 'several records have a field minimum, use ' "$tmp/err"
# A field is found by its name in a unit with a mistake, and the error is shown.
sed 's/Available(stock) -/Available(stock, 1) -/' "$tmp/shops/area/south.nave" > "$tmp/changed"
mv "$tmp/changed" "$tmp/shops/area/south.nave"
"$nave" context "$tmp/shops/main.nave" Stock.minimum --lines > "$tmp/actual"
grep -q '^area/south.nave:7: model.Available expects 1 input, got 2' "$tmp/actual"
grep -q '^area/south.nave:7 Low: ' "$tmp/actual"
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
