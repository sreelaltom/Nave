#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cat > "$tmp/main.nave" <<'PROGRAM'
unit Main
    out Int
    let a = (2 + 3) * (9 - 4)
    let b = -7 + 2
    if (3 * 4 == 12) == true
        => a + b
    else
        => 0
    end
end
PROGRAM
for backend in native c; do
    [ "$(./build/nave run "$tmp/main.nave" --backend "$backend")" = 20 ]
done
cat > "$tmp/main.nave" <<'PROGRAM'
unit Main
    out Int
    => 9223372036854775807 + 1
end
PROGRAM
[ "$(./build/nave run "$tmp/main.nave" --backend native)" = -9223372036854775808 ]
cat > "$tmp/main.nave" <<'PROGRAM'
unit Main
    out Bool
    => not ( -3 >= -2 )
end
PROGRAM
for backend in native c; do
    [ "$(./build/nave run "$tmp/main.nave" --backend "$backend")" = true ]
done
