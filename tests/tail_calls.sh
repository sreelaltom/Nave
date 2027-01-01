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
