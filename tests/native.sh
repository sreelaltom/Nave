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

if [ "$(uname -s)" = Linux ] && [ "$(uname -m)" = x86_64 ]; then
    # No C compiler should be needed for direct compilation.
    [ "$(CC=missing-compiler "$nave" run examples/fibonacci.nave --backend native)" = 55 ]
    CC=missing-compiler "$nave" build examples/fibonacci.nave --backend native -o "$tmp/fib"
    [ "$("$tmp/fib")" = 55 ]

    cat > "$tmp/args.nave" <<'PROGRAM'
unit Select
    enabled: Bool
    a: Int
    b: Int
    out Int
    if enabled
        let result = a * 3 - b
        => result
    else
        => b
    end
end

unit Flag
    value: Bool
    out Bool
    => not value
end

unit Main
    out Int
    => Select(true, 4, 2)
end
PROGRAM
    [ "$(CC=missing-compiler "$nave" run "$tmp/args.nave" --backend native)" = 10 ]
    [ "$("$nave" run "$tmp/args.nave" --backend native --entry Select true 4 2)" = 10 ]
    [ "$("$nave" run "$tmp/args.nave" --backend native --entry Select false 4 -7)" = -7 ]
    [ "$("$nave" run "$tmp/args.nave" --backend native --entry Flag true)" = false ]
    [ "$("$nave" run "$tmp/args.nave" --backend native --entry Flag false)" = true ]
    [ "$("$nave" run "$tmp/args.nave" --backend native --entry Select false 0 -9223372036854775808)" = -9223372036854775808 ]
    [ "$("$nave" run "$tmp/args.nave" --backend native --entry Select false 0 9223372036854775807)" = 9223372036854775807 ]
    if "$nave" run "$tmp/args.nave" --backend native --entry Select false 0 9223372036854775808; then
        echo "Expected integer range error" >&2
        exit 1
    fi
    if "$nave" run "$tmp/args.nave" --backend native --entry Flag nope; then
        echo "Expected Boolean argument error" >&2
        exit 1
    fi
    for a in -20 0 15 9223372036854775807; do
        for b in -7 0 11; do
            direct=$("$nave" run "$tmp/args.nave" --backend native --entry Select true "$a" "$b")
            via_c=$("$nave" run "$tmp/args.nave" --backend c --entry Select true "$a" "$b")
            [ "$direct" = "$via_c" ]
        done
    done
    if "$nave" check examples/order.nave >/dev/null &&
       "$nave" run examples/order.nave --backend native >/dev/null 2>&1; then
        echo "Expected Decimal to require the C backend" >&2
        exit 1
    fi
    echo "Direct x86-64 backend tests passed"
fi
