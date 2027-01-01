#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cat > "$tmp/main.nave" <<'PROGRAM'
unit Twice
    x: Int
    out Int
    => x * 2
end
unit Pair
    a: Int
    b: Int
    out Int
    => a - b
end
unit Main
    out Int
    let unused = 3 * 4
    let x = Twice(7)
    => Pair(x, 3)
end
PROGRAM
for backend in native c; do
    [ "$(./build/nave run "$tmp/main.nave" --backend "$backend")" = 11 ]
done
cat > "$tmp/main.nave" <<'PROGRAM'
unit Main
    out Int
    let unused = [1][2]
    => 0
end
PROGRAM
# A potentially failing expression must still execute.
if ./build/nave run "$tmp/main.nave" --backend native > "$tmp/out" 2>&1; then
    exit 1
fi
grep -q 'list index out of bounds' "$tmp/out"
