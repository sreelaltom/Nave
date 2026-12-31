#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cp examples/modules/pricing.nave "$tmp/pricing.nave"
for doc in docs/language.md; do
    awk -v dir="$tmp" '
        /^\`\`\`nave$/ { n++; active=1; next }
        /^\`\`\`$/ { active=0; next }
        active { print > (dir "/example" n ".nave") }
    ' "$doc"
done
for example in "$tmp"/*.nave; do
    [ -f "$example" ]
    ./build/nave check "$example" >/dev/null
done
echo "Documentation examples passed"
