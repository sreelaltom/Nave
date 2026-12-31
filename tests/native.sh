#!/bin/sh
set -eu
nave=./build/nave
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

[ "$("$nave" check examples/order.nave)" = "OK" ]
[ "$("$nave" run examples/order.nave)" = "63.5" ]
[ "$("$nave" run examples/order.nave --entry Total 4.5 2)" = "9" ]
[ "$("$nave" run examples/order.nave --entry Shipping 20)" = "12" ]
"$nave" build examples/order.nave -o "$tmp/order"
[ "$("$tmp/order")" = "63.5" ]
"$nave" context examples/order.nave --unit OrderTotal --deps --source --json > "$tmp/context"
grep -q '"dependencies":\["Shipping","Total"\]' "$tmp/context"
grep -q '"source":"unit OrderTotal' "$tmp/context"

cat > "$tmp/bad.nave" <<'PROGRAM'
unit Main
    out Int
    => true
end
PROGRAM
if "$nave" check "$tmp/bad.nave" > "$tmp/out" 2>&1; then
    echo "Expected a type error" >&2
    exit 1
fi
grep -q '3: expected Int, got Bool' "$tmp/out"

cat > "$tmp/unary.nave" <<'PROGRAM'
unit Main
    out Int
    let x = 5
    => - -x
end
PROGRAM
[ "$("$nave" run "$tmp/unary.nave")" = "5" ]

cat > "$tmp/branch.nave" <<'PROGRAM'
unit Main
    out Bool
    if 3 < 4
        => not false
    else
        => false
    end
end
PROGRAM
[ "$("$nave" run "$tmp/branch.nave")" = "true" ]
echo "Native compiler tests passed"
