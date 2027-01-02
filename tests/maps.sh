#!/bin/sh
# Maps in every place a type can have, and the messages for their mistakes.
set -eu
nave=$PWD/build/nave
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cd "$tmp"
cat > stock.nave <<'P'
export record Item
    name: Text
    price: Decimal
end

export record Shop
    items: Map[Int, Item]
    tags: Map[Text, List[Text]]
end

export unit Named
    items: Map[Int, Item]
    out Map[Text, Item]
    var found = Map[Text, Item]()
    for id in keys(items)
        set found = put(found, items[id].name, items[id])
    end
    => found
end
P
cat > main.nave <<'P'
import "stock.nave" as stock

record ResultMap
    ok: Bool
    value: Map[Int, stock.Item]
    error: Text
end

# Names of map operations can still be used.
unit get
    keys: Int
    out Int
    => keys + 1
end

unit Load
    good: Bool
    out ResultMap
    if not good
        => fail "no items"
    end
    => Map[Int, stock.Item](7: stock.Item("Tea", 2.5), 3: stock.Item("Jam", 4))
end

unit First
    good: Bool
    out ResultMap
    let items = try Load(good)
    => remove(items, 3)
end

unit Main
    out List[Text]
    let items = Load(true).value
    let shop = stock.Shop(items, tags: Map[Text, List[Text]]("hot": []))
    let named = stock.Named(shop.items)
    let whole = Map[Text, Decimal]("a": 1)
    let same = put(put(items, 3, items[7]), 3, items[3])
    => [toJson(shop), toJson(keys(named)), toText(named["Jam"].price), toJson(First(true)), toJson(First(false)), toText(whole["a"] / 2), toText(size(same)), toText(get(1)), toJson(keys(items))]
end
P
cat > expected <<'P'
[{"items":{"7":{"name":"Tea","price":2.5},"3":{"name":"Jam","price":4}},"tags":{"hot":[]}}, ["Tea","Jam"], 4, {"ok":true,"value":{"7":{"name":"Tea","price":2.5}},"error":""}, {"ok":false,"value":{},"error":"no items"}, 0.5, 2, 2, [7,3]]
P
cat > print.nave <<'P'
unit Main
    out Map[Text, Map[Int, List[Bool]]]
    => Map[Text, Map[Int, List[Bool]]]("a": Map[Int, List[Bool]](1: [true], -2: []), "b": Map[Int, List[Bool]]())
end
P
printf 'unit Main\n    out Int\n    let m = Map[Text, Int]("a": 1)\n    => m["b"]\nend\n' > missing.nave
printf 'unit Main\n    out Int\n    => Map[Int, Int]()[-4]\nend\n' > number.nave
for backend in native c; do
    "$nave" run main.nave --backend $backend | diff expected -
    NAVE_GC_STRESS=1 "$nave" run main.nave --backend $backend | diff expected -
    [ "$("$nave" run print.nave --backend $backend)" = '{a: {1: [true], -2: []}, b: {}}' ]
    if "$nave" run missing.nave --backend $backend 2> error; then exit 1; fi
    [ "$(cat error)" = 'nave:missing.nave:4: the map has no key "b"' ]
    if "$nave" run number.nave --backend $backend 2> error; then exit 1; fi
    [ "$(cat error)" = 'nave:number.nave:3: the map has no key -4' ]
done
"$nave" context main.nave stock.Named | grep -q '^unit Named\|^export unit Named'
"$nave" context stock.nave Named | grep -q '^record Item(name: Text, price: Decimal)\|Item'
while IFS='|' read -r statement message correct; do
    printf 'record P\n    a: Int\nend\nunit Main\n    out Int\n    var m = Map[Text, Int]()\n    %s\n    => 1\nend\n' "$statement" > wrong.nave
    if "$nave" check wrong.nave 2> error; then echo "accepted: $statement" >&2; exit 1; fi
    { echo "wrong.nave:7: $message"
      if [ -n "$correct" ]; then printf -- '-    %s\n+    %s\n' "$statement" "$correct"; else printf '     %s\n' "$statement"; fi; } | diff - error
done <<'P'
let x = put(m, 1, 1)|the keys of this map are Text, got Int
let x = put(m, "a", "b")|the values of this map are Int, got Text
let x = put(m, "a")|put is used as put(map, key, value)
let x = get(m, "a")|get is used as get(map, key, fallback)
let x = has([1], 1)|has is used as has(map, key), got List[Int] as map
let x = m[1]|the keys of this map are Text, got Int
let x = Map[P, Int]()|the keys of a map are Int or Text, not P
let x = Map[Text, Nope]()|unknown type Nope
let x = Map[Text, Int]("a", 1)|write each entry as key: value, as in Map[Text, Int]("a": 1)
let x = Map()|expected [
let x = m.keys()|a map has no fields or methods|let x = keys(m)
let x = m.size|use size(value) for the length of a Text, List or Map|let x = size(m)
let x = "a" in m|unexpected token in, use has(map, key) for a map, or ContainsInt or ContainsText from std/collections.nave
let x = m == m|cannot compare Map[Text, Int] and Map[Text, Int], compare their fields or elements
let x = {"a": 1}|unexpected character {, create a record with Name(field: value) or a map with Map[Text, Int]("a": 1)
set m["a"] = 1|an element cannot be changed|set m = put(m, "a", 1)
P
printf 'record P\n    a: Map[Bool, Int]\n    b: Map[Text]\nend\nunit Main\n    out Int\n    for k in Map[Int, Int]()\n        let a = k\n    end\n    => 1\nend\n' > wrong.nave
if "$nave" check wrong.nave 2> error; then exit 1; fi
cat > expected <<'P'
wrong.nave:3: a map needs the types of its keys and values, as in Map[Text, Int]
     b: Map[Text]
wrong.nave:7: for requires a List
-    for k in Map[Int, Int]()
+    for k in keys(Map[Int, Int]())
P
diff expected error
# Values may have any name that the C runtime uses itself.
cat > names.nave <<'P'
unit Main
    take: Int
    out Text
    let concat = "a" + "b"
    var map = Map[Text, Int]("x": take)
    for hash in keys(map)
        set map = put(map, hash + concat, size(concat))
    end
    let runtime = append([1], 2)
    => toJson(map) + toJson(runtime) + toText(1.5)
end
P
for backend in native c; do [ "$("$nave" run names.nave --backend $backend 5)" = '{"x":5,"xab":2}[1,2]1.5' ]; done
echo "Map checks passed"
