#!/bin/sh
# Units whose inputs have a type such as T work for every type.
set -eu
nave=$PWD/build/nave
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
ln -s "$PWD/std" "$tmp/std"
cd "$tmp"
both() {
    for backend in native c; do
        "$nave" run main.nave --backend "$backend" > "actual.$backend" 2>&1 || { cat "actual.$backend" >&2; exit 1; }
        diff expected "actual.$backend" || { echo "$backend: $1" >&2; exit 1; }
    done
}
cat > pairs.nave <<'P'
export record Pair
    left: Text
    right: Int
end
export unit Filled
    value: V
    times: Int
    out List[V]
    var all = List[V]()
    while size(all) < times
        set all = append(all, value)
    end
    => all
end
export unit Swapped
    pairs: List[K]
    by: Map[Text, V]
    out Map[Text, List[K]]
    var all = Map[Text, List[K]]()
    for key in keys(by)
        set all = put(all, key, Turned(pairs))
    end
    => all
end
unit Turned
    values: List[T]
    out List[T]
    var all = List[T]()
    var at = size(values)
    while at > 0
        set at = at - 1
        set all = append(all, values[at])
    end
    => all
end
P
cat > main.nave <<'P'
import "pairs.nave" as pairs
import "std/collections.nave" as items
record Item
    name: Text
    price: Decimal
end
unit Pick
    yes: Bool
    a: T
    b: T
    out T
    if yes
        => a
    end
    => b
end
unit Deep
    n: Int
    value: T
    made: List[T]
    out List[T]
    if n == 0
        => made
    end
    => Deep(n - 1, value, append(made, value))
end
unit Nested
    values: List[T]
    depth: Int
    out Text
    => toJson([values, pairs.Filled(values[0], depth)])
end
unit Prices
    list: List[Item]
    out List[Decimal]
    var all = List[Decimal]()
    for item in list
        set all = append(all, item.price)
    end
    => all
end
unit Main
    out Text
    let list = [Item("b", 2), Item("a", 3.5), Item("c", 2)]
    var lines = List[Text]()
    set lines = append(lines, toJson(items.SortBy(list, Prices(list))))
    set lines = append(lines, toJson(items.SortBy([1, 2, 3, 4, 5], ["e", "b", "c", "b", "a"])))
    set lines = append(lines, toJson(items.SortBy(List[Item](), List[Int]())))
    set lines = append(lines, toJson([items.First(list, Item("", 0)).name, items.Last([list], []) [1].name]))
    set lines = append(lines, toJson(items.Slice(list, 1, 1)) + toJson(items.Concat([pairs.Pair("x", 1)], [])))
    set lines = append(lines, toJson([items.Contains([1.5], 1), items.Contains([true], true), items.Contains(["a"], "b")]))
    set lines = append(lines, toJson(pairs.Swapped([[1], [2, 3]], Map[Text, Item]("q": list[0]))))
    set lines = append(lines, toJson(Pick(true, 1, 2.5)) + toJson(Pick(b: "z", a: "y", yes: false)) + toJson(Pick(true, list, [])))
    set lines = append(lines, Nested([true, false], 2) + Nested(["x"], 1))
    set lines = append(lines, toText(size(Deep(100000, "a", []))))
    => joinText(lines, "\n")
end
P
cat > expected <<'P'
[{"name":"b","price":2},{"name":"c","price":2},{"name":"a","price":3.5}]
[5,2,4,3,1]
[]
["b","a"]
[{"name":"a","price":3.5}][{"left":"x","right":1}]
[false,true,false]
{"q":[[2,3],[1]]}
1"z"[{"name":"b","price":2},{"name":"a","price":3.5},{"name":"c","price":2}]
[[true,false],[true,true]][["x"],["x"]]
100000
P
both "generic units"

# message BODY EXPECTED: the first line that nave check prints for a statement in line 23.
cat > start.nave <<'P'
import "std/collections.nave" as items
record Item
    name: Text
end
unit Largest
    values: List[T]
    out T
    var best = values[0]
    for value in values
        if value > best
            set best = value
        end
    end
    => best
end
unit Wider
    value: T
    out Int
    => Wider([value])
end
unit Main
    out Int
P
message() {
    { cat start.nave; printf '    let x = %s\n    => 1\nend\n' "$1"; } > main.nave
    "$nave" check main.nave > actual 2>&1 || true
    echo "$2" > expected
    grep "^main.nave:" actual | diff expected - || { echo "message for $1" >&2; exit 1; }
}
sed -i '/^unit Wider/,/^end/d' start.nave
message 'Largest([Item("x")])' 'main.nave:10: cannot compare Item and Item, compare their fields or elements (with T as Item in the call on line main.nave:18)'
message 'items.Contains([Item("x")], Item("x"))' 'main.nave:18: items.Contains cannot have T as Item: cannot compare Item and Item, compare their fields or elements'
message 'items.Contains([1], "a")' 'main.nave:18: items.Contains input item expects Int, got Text'
message 'items.Reverse([])' 'main.nave:18: the type T is not known here, give an empty list its type, such as List[Int](): items.Reverse(values: List[T]) out List[T]'
message 'items.Contains([1])' 'main.nave:18: items.Contains expects 2 inputs, got 1: items.Contains(values: List[T], item: T) out Bool'
message 'items.ContainsInt([1], 2)' 'main.nave:18: module items does not export ContainsInt'
grep -q '^+ *let x = items.Contains(\[1\], 2)$' actual
message 'items.Sort([1])' 'main.nave:18: module items does not export Sort, use items.SortBy or items.SortInt or items.SortText'
# A change to a generic unit runs the tests that use it again.
cat > main.nave <<'P'
unit Twice
    value: T
    out List[T]
    => [value, value]
end
test "twice"
    Twice("a") == ["a", "a"]
end
test "other"
    1 == 1
end
P
NAVE_CACHE=$tmp/cache
export NAVE_CACHE
[ "$("$nave" test main.nave)" = "OK, 2 tests" ]
sed -i 's/value, value/value/' main.nave
"$nave" test main.nave > actual 2>&1 && exit 1
grep -qF 'main.nave:7: Twice("a") is ["a"], not ["a","a"]' actual
echo "Generic unit tests passed"
