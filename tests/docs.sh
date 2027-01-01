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
# Compare Name/argument-count pairs, expanding T to Int and Text.
{ sed -n '/^## Standard library/,/^## Commands/p' "$guide"; cat docs/ai-libraries.md; } | grep '^- `' | grep -oE '[A-Za-z0-9]+\([^)]*\)' | awk '
    { name=$0; sub(/\(.*/,"",name); args=$0; sub(/^[^(]*\(/,"",args); sub(/\)$/,"",args)
      if (name == "Format") args="a, b"
      if (name ~ /^(Date|Number|Field|Response|Header|Server|Call|Connection)$/) next
      n=args == "" ? 0 : split(args,parts,",")
      if (name ~ /T$/) { sub(/T$/,"",name); print name "Int/" n; print name "Text/" n }
      else print name "/" n }' | sort -u > "$tmp/listed"
awk '/^export unit / { name=$3; n=0; next } /^ +uses / { next } name && / out / { print name "/" n; name="" } name { n++ }' std/*.nave | sort -u > "$tmp/exported"
diff "$tmp/listed" "$tmp/exported"
echo "AI guide checks passed"
