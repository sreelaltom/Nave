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
# The AI guide must compile and list every exported library unit correctly.
guide=docs/ai-guide.md
mkdir -p "$tmp/guide/std" "$tmp/guide/docs"
cp std/*.nave "$tmp/guide/std/"
awk '/^```nave$/ { active=1; next } /^```$/ { active=0 } active' "$guide" > "$tmp/guide/docs/main.nave"
for backend in native c; do
    [ "$(./build/nave run "$tmp/guide/docs/main.nave" --backend "$backend")" = 'Tea, Jam: 6.50' ]
done
# Compare Name/argument-count pairs, expanding T to Int and Text.
grep -E '^- `(text|math|collections|core).nave`' "$guide" | grep -oE '[A-Za-z]+\([^)]*\)' | awk '
    { name=$0; sub(/\(.*/,"",name); args=$0; sub(/^[^(]*\(/,"",args); sub(/\)$/,"",args)
      if (name == "Format") args="a, b"
      n=args == "" ? 0 : split(args,parts,",")
      if (name ~ /T$/) { sub(/T$/,"",name); print name "Int/" n; print name "Text/" n }
      else print name "/" n }' | sort > "$tmp/listed"
awk '/^export unit / { name=$3; n=0; next } name && / out / { print name "/" n; name="" } name { n++ }' std/*.nave | sort > "$tmp/exported"
diff "$tmp/listed" "$tmp/exported"
echo "AI guide checks passed"
