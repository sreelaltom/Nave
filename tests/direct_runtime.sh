#!/bin/sh
set -eu
if [ "$(uname -s)" != Linux ] || [ "$(uname -m)" != x86_64 ] ||
   [ ! -e /lib64/ld-linux-x86-64.so.2 ]; then
    echo "Direct runtime tests skipped on this host"
    exit 0
fi
nave=./build/nave
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cat > "$tmp/runtime.nave" <<'PROGRAM'
record Item
    name: Text
    amounts: List[Decimal]
end

unit Describe
    prefix: Text
    out Text
    let items = [Item("Zoë", [1.5, 2]), Item("李", List[Decimal]())]
    var result = prefix
    for item in items
        set result = result + item.name
        for amount in item.amounts
            var value = 0.5
            set value = 2
            if amount == value
                set result = result + "!"
            else
                set result = result + "."
            end
        end
    end
    => result
end

unit Main
    out List[Item]
    => [Item(Describe("Hi "), [2, 3.5]), Item("empty", List[Decimal]())]
end

unit Length
    value: Text
    out Int
    => size(value)
end
PROGRAM
CC=missing-compiler "$nave" build "$tmp/runtime.nave" --backend native -o "$tmp/direct"
"$nave" build "$tmp/runtime.nave" --backend c -o "$tmp/via-c"
[ "$("$tmp/direct")" = "$("$tmp/via-c")" ]
[ "$("$tmp/direct")" = '[{name: Hi Zoë.!李, amounts: [2, 3.5]}, {name: empty, amounts: []}]' ]
for name in '' hello 'Zoë' '李'; do
    direct=$(CC=missing-compiler "$nave" run "$tmp/runtime.nave" --backend native --entry Length "$name")
    via_c=$("$nave" run "$tmp/runtime.nave" --backend c --entry Length "$name")
    [ "$direct" = "$via_c" ]
done
cat > "$tmp/bounds.nave" <<'PROGRAM'
unit Main
    out Int
    => [4, 5][-1]
end
PROGRAM
if "$nave" run "$tmp/bounds.nave" --backend native > "$tmp/error" 2>&1; then
    echo "Expected a bounds error" >&2; exit 1
fi
grep -q 'nave:3: list index out of bounds' "$tmp/error"
echo "Direct runtime tests passed"
