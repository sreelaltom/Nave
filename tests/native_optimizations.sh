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
# Every reachable unit starts on a 64-byte boundary.
cat > "$tmp/main.nave" <<'PROGRAM'
unit Even
    n: Int
    out Bool
    if n == 0
        => true
    else
        => Odd(n - 1)
    end
end
unit Odd
    n: Int
    out Bool
    if n == 0
        => false
    else
        => Even(n - 1)
    end
end
unit Main
    out Bool
    => Even(10)
end
PROGRAM
./build/nave build "$tmp/main.nave" --backend native -o "$tmp/app"
[ "$("$tmp/app")" = true ]
# push rbp; mov rbp, rsp; sub rsp, imm32
LC_ALL=C grep -obaP '\x55\x48\x89\xe5\x48\x81\xec' "$tmp/app" | cut -d: -f1 > "$tmp/offsets"
[ "$(wc -l < "$tmp/offsets")" -eq 3 ]
while read -r offset; do
    [ $((offset % 64)) -eq 0 ]
done < "$tmp/offsets"
