#!/bin/sh
set -eu
nave=./build/nave
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM

[ "$("$nave" run examples/modules/main.nave)" = 10 ]
"$nave" context examples/modules/main.nave --unit pricing.Total | grep -q "unit pricing.nave::Total"
"$nave" context examples/modules/main.nave --unit Main --deps --source --json > "$tmp/context"
grep -q '"unit":"pricing.nave::Total"' "$tmp/context"
grep -q '"record":"pricing.nave::Item"' "$tmp/context"
grep -q '"imports":{"pricing":"pricing.nave"}' "$tmp/context"

cat > "$tmp/shared.nave" <<'PROGRAM'
export record Value
    number: Int
end
export unit Get
    value: Value
    out Int
    => value.number
end
unit Hidden
    out Int
    => 7
end
PROGRAM
cat > "$tmp/left.nave" <<'PROGRAM'
import "shared.nave" as shared
export unit Make
    out shared.Value
    => shared.Value(3)
end
PROGRAM
cat > "$tmp/right.nave" <<'PROGRAM'
import "shared.nave" as shared
export unit Make
    out shared.Value
    => shared.Value(4)
end
PROGRAM
cat > "$tmp/main.nave" <<'PROGRAM'
import "left.nave" as left
import "right.nave" as right
import "shared.nave" as shared
unit Main
    out Int
    let values = List[shared.Value](left.Make(), right.Make())
    => shared.Get(values[0]) + shared.Get(values[1])
end
PROGRAM
[ "$(CC=missing-compiler "$nave" run "$tmp/main.nave" --backend native)" = 7 ]
[ "$("$nave" run "$tmp/main.nave" --backend c)" = 7 ]
"$nave" check "$tmp/main.nave" --incremental | grep -q '^OK$'
"$nave" check "$tmp/main.nave" --incremental | grep -q 'cached'
"$nave" build "$tmp/main.nave" --backend native --incremental -o "$tmp/app"
"$nave" build "$tmp/main.nave" --backend native --incremental -o "$tmp/app"
[ "$("$tmp/app")" = 7 ]
printf 'changed' >> "$tmp/app"
"$nave" build "$tmp/main.nave" --backend native --incremental -o "$tmp/app"
[ "$("$tmp/app")" = 7 ]

# Editing a transitive dependency invalidates both caches.
sed 's/=> value.number/=> value.number + 1/' "$tmp/shared.nave" > "$tmp/changed"
mv "$tmp/changed" "$tmp/shared.nave"
"$nave" check "$tmp/main.nave" --incremental | grep -q '^OK$'
"$nave" build "$tmp/main.nave" --backend native --incremental -o "$tmp/app"
[ "$("$tmp/app")" = 9 ]

cat > "$tmp/bad.nave" <<'PROGRAM'
import "shared.nave" as shared
unit Main
    out Int
    => shared.Hidden()
end
PROGRAM
if "$nave" check "$tmp/bad.nave" > "$tmp/error" 2>&1; then exit 1; fi
grep -q 'does not export Hidden' "$tmp/error"

cat > "$tmp/a.nave" <<'PROGRAM'
import "b.nave" as b
unit Main
    out Int
    => 1
end
PROGRAM
cat > "$tmp/b.nave" <<'PROGRAM'
import "a.nave" as a
export unit B
    out Int
    => 2
end
PROGRAM
if "$nave" check "$tmp/a.nave" > "$tmp/error" 2>&1; then exit 1; fi
grep -q 'import cycle' "$tmp/error"

cat > "$tmp/error.nave" <<'PROGRAM'
export unit Broken
    out Int
    => true
end
PROGRAM
cat > "$tmp/root.nave" <<'PROGRAM'
import "error.nave" as other
unit Main
    out Int
    => other.Broken()
end
PROGRAM
if "$nave" check "$tmp/root.nave" --incremental > "$tmp/error" 2>&1; then exit 1; fi
grep -q 'error.nave:3: expected Int, got Bool' "$tmp/error"
[ ! -e "$tmp/root.nave.nave-cache" ]

cat > "$tmp/alias.nave" <<'PROGRAM'
import "shared.nave" as shared
unit Main
    shared: Int
    out Int
    => shared
end
PROGRAM
if "$nave" check "$tmp/alias.nave" > "$tmp/error" 2>&1; then exit 1; fi
grep -q 'conflicts with import alias' "$tmp/error"
echo "Module and incremental tests passed"

"$nave" context "$tmp/main.nave" --unit Main --deps --source --compact > "$tmp/compact"
grep -q '# imports left=left.nave right=right.nave shared=shared.nave' "$tmp/compact"
grep -q '# shared.nave:' "$tmp/compact"
if "$nave" context "$tmp/main.nave" --compact > "$tmp/error" 2>&1; then exit 1; fi
grep -q 'requires --source' "$tmp/error"
# Unused imports do not appear in a selected source bundle.
cat > "$tmp/select.nave" <<'PROGRAM'
import "left.nave" as left
import "right.nave" as right
unit Main
    out Int
    let value = left.Make()
    => 1
end
PROGRAM
"$nave" context "$tmp/select.nave" --unit Main --source --compact > "$tmp/selected"
grep -q 'left=left.nave' "$tmp/selected"
if grep -q 'right=right.nave' "$tmp/selected"; then exit 1; fi
