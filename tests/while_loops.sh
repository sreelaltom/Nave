#!/bin/sh
# while repeats as long as its condition holds, on both backends.
set -eu
root=$(CDPATH= cd -- "$(dirname "$0")/.." && pwd)
nave=${NAVE:-"$root/build/nave"}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
ln -s "$root/std" std
cat > main.nave <<'P'
import "std/collections.nave" as items
import "std/io.nave" as io

unit Steps
    n: Int
    out Int
    var value = n
    var count = 0
    while value != 1
        if value % 2 == 0
            set value = value / 2
        else
            set value = value * 3 + 1
        end
        set count = count + 1
    end
    => count
end

# Only a return leaves the loop, so nothing has to follow it.
unit FirstAbove
    limit: Int
    out Int
    var value = 1
    while true
        if value > limit
            => value
        end
        set value = value * 2
    end
end

unit Words
    count: Int
    out Text
    var words = List[Text]()
    while size(words) < count and size(joinText(words, "")) < 40
        set words = append(words, "w" + toText(size(words)))
    end
    => joinText(words, ",")
end

unit Nested
    out Int
    var total = 0
    var row = 0
    while row < 4
        var column = 0
        while column < row
            set total = total + row * column
            set column = column + 1
        end
        for extra in items.RangeInt(0, row)
            set total = total + extra
        end
        set row = row + 1
    end
    => total
end

unit Never
    out Int
    var x = 1
    while false
        set x = 2
    end
    while x > 1
        set x = 3
    end
    => x
end

# The list that is shown must not change with the one that grows.
unit Kept
    out Text
    var list = [1]
    var before = list
    while size(list) < 6
        set before = list
        set list = append(list, size(list) * 10)
    end
    => toJson(before: before, list: list)
end

unit Lines
    uses console
    out Int
    var count = 0
    while NextLine()
        set count = count + 1
    end
    => count
end
unit NextLine
    uses console
    out Bool
    => io.ReadLine().ok
end

unit Main
    uses console
    out Text
    let lines = Lines()
    => joinText([toText(Steps(27)), toText(FirstAbove(2000)), Words(3), Words(1000), toText(Nested()), toText(Never()), Kept(), toText(lines)], " ")
end
P
expected='111 2048 w0,w1,w2 w0,w1,w2,w3,w4,w5,w6,w7,w8,w9,w10,w11,w12,w13,w14,w15,w16 15 1 {"before":[1,10,20,30,40],"list":[1,10,20,30,40,50]} 3'
for backend in native c; do
    for stress in '' 1; do
        actual=$(printf 'a\nb\nc\n' | NAVE_GC_STRESS=$stress "$nave" run main.nave --backend $backend)
        [ "$actual" = "$expected" ] || { echo "$backend: $actual" >&2; exit 1; }
    done
done

# Each mistake stands alone in its program.
reports() {
    cat > wrong.nave
    if "$nave" check wrong.nave 2> error; then echo "accepted: $1" >&2; exit 1; fi
    printf '%s\n' "$@" | diff - error
}
printf 'unit Main\n    out Int\n    var x = 3\n    while x\n        set x = x - 1\n    end\n    => x\nend\n' |
    reports 'wrong.nave:4: while requires Bool, got Int' '-    while x' '+    while x != 0'
printf 'unit Main\n    out Int\n    var x = 3\n    while x > 1\n        => x\n    end\nend\n' |
    reports 'wrong.nave:1: Main does not return on every path' ' unit Main'
printf 'unit Main\n    out Int\n    while true\n        => 1\n    end\n    => 2\nend\n' |
    reports 'wrong.nave:6: unreachable statement' '     => 2'
printf 'unit Main\n    out Int\n    var x = 3\n    while (x > 1):\n        set x = x - 1\n    end\n    => x\nend\n' |
    reports 'wrong.nave:4: unexpected token :' '-    while (x > 1):' '+    while (x > 1)'
echo "While loop tests passed"
