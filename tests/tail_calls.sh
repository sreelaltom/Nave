#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cat > "$tmp/main.nave" <<'PROGRAM'
unit Loop
    n: Int
    a: Int
    b: Int
    out Int
    if n == 0
        => a
    else
        => Loop(n - 1, b, a + b)
    end
end
unit Main
    out Int
    => Loop(1000000, 0, 0)
end
PROGRAM
[ "$(./build/nave run "$tmp/main.nave" --backend native)" = 0 ]
[ "$(./build/nave run "$tmp/main.nave" --backend native --entry Loop 10 0 1)" = 55 ]
[ "$(./build/nave run "$tmp/main.nave" --backend c --entry Loop 10 0 1)" = 55 ]
# Both backends repeat without using stack, also with inputs of several types that change places.
cat > "$tmp/swap.nave" <<'EOF'
unit Swap
    a: Int
    b: Decimal
    n: Int
    names: List[Text]
    out Text
    for name in names
        if n > 0
            => Swap(n, a, n - 1, [toText(a), name])
        end
    end
    => toText(a) + " " + toText(b) + " " + names[0]
end

unit Main
    out Text
    => Swap(1, 2, 3000000, ["x"])
end
EOF
for backend in native c; do
    [ "$(./build/nave run "$tmp/swap.nave" --backend "$backend")" = '1 2 2' ]
done
