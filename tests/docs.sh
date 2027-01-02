#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
# The AI guide and its library page must compile and list every exported library unit correctly.
guide=docs/ai-guide.md
mkdir -p "$tmp/guide/std" "$tmp/guide/docs"
cp std/*.nave "$tmp/guide/std/"
awk '/^```nave$/ { active=1; next } /^```$/ { active=0 } active' "$guide" > "$tmp/guide/docs/main.nave"
for backend in native c; do
    [ "$(./build/nave run "$tmp/guide/docs/main.nave" --backend "$backend")" = 'Tea, Jam: 6.50' ]
done
awk -v base="$tmp/guide/docs/libraries" '/^```nave$/ { n++; active=1; next } /^```$/ { active=0 } active { print > (base n ".nave") }' docs/ai-libraries.md
[ "$(./build/nave run "$tmp/guide/docs/libraries1.nave")" = "$(printf 'Loading\nmissing.json: No such file or directory')" ]
./build/nave check "$tmp/guide/docs/libraries2.nave" > /dev/null
python3 tests/contracts.py
python3 tests/doc_checks.py
echo "AI guide checks passed"
