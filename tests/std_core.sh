#!/bin/sh
set -eu
nave=./build/nave
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
for backend in native c; do
    [ "$("$nave" run examples/std/core.nave --backend "$backend")" = 42 ]
done
cp std/core.nave "$tmp/core.nave"
cat > "$tmp/main.nave" <<'PROGRAM'
import "core.nave" as core
unit Main
    out Bool
    let a = core.NoneInt()
    let b = core.SomeText("hello")
    let c = core.ErrInt("failed")
    let d = core.OkText("done")
    let e = core.OkInt(7)
    let f = core.ErrText("missing")
    => core.OrInt(a, 9) == 9
end
PROGRAM
# Each constructor is checked above. Exercise field values and both branches.
[ "$("$nave" run "$tmp/main.nave")" = true ]
sed -i 's/=> core.OrInt(a, 9) == 9/=> core.OrText(b, "") == "hello"/' "$tmp/main.nave"
[ "$("$nave" run "$tmp/main.nave")" = true ]
sed -i 's/=> core.OrText(b, "") == "hello"/=> c.error == "failed"/' "$tmp/main.nave"
[ "$("$nave" run "$tmp/main.nave")" = true ]
