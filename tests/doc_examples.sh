#!/bin/sh
# Run the examples in the documentation and check their stated results.
set -eu
nave="$PWD/build/nave"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cp -r std "$tmp/std"
cp examples/modules/pricing.nave "$tmp/pricing.nave"
export LC_ALL=C.UTF-8

# Programs followed by an output block must print it. Others must compile.
programs=0
for doc in getting-started language standard-library; do
    awk -v base="$tmp/$doc" '
        /^```nave/ { n++; file=base "-" n ".nave"; args=$0
                     if (sub(/^```nave args="/,"",args)) { sub(/"$/,"",args); print args > (base "-" n ".args") }
                     next }
        /^```output$/ { file=base "-" n ".out"; next }
        /^```/ { file=""; next }
        file { print > file }' "docs/$doc.md"
done
for program in "$tmp"/*-*.nave; do
    base=${program%.nave}
    if [ -f "$base.out" ]; then
        args=
        if [ -f "$base.args" ]; then args=$(cat "$base.args"); fi
        for backend in native c; do
            # Example arguments contain no spaces, so splitting is intended.
            "$nave" run "$program" --backend "$backend" $args > "$tmp/actual" 2> "$tmp/err" ||
                { echo "$base failed: $(cat "$tmp/err")" >&2; exit 1; }
            diff "$base.out" "$tmp/actual" || { echo "$base prints something else" >&2; exit 1; }
        done
        programs=$((programs+1))
    else
        "$nave" check "$program" > /dev/null
    fi
done

imports='import "std/text.nave" as text
import "std/math.nave" as math
import "std/collections.nave" as items
import "std/core.nave" as core
'
# Table cells are separated by " | " and wrapped in backquotes.
cells() { awk -F ' \\| ' -v tag="$2" 'index($0,tag) { print }' "docs/$1.md" | grep '^| `' || true; }
cell() { printf '%s\n' "$1" | awk -F ' \\| ' -v n="$2" '{ c=$n; sub(/^\| /,"",c); sub(/ \|$/,"",c); gsub(/^`|`$/,"",c); print c }'; }
evaluate() {
    printf '%sunit Main\n    out %s\n    => %s\nend\n' "$imports" "$1" "$2" > "$tmp/row.nave"
    actual=$("$nave" run "$tmp/row.nave" --backend native)
    [ "$actual" = "$3" ] || { echo "$2 gives $actual, documented as $3" >&2; exit 1; }
}

# Library rows: unit, behavior, example, result. The unit gives the result type.
rows=0
: > "$tmp/documented"
for module in text math items core; do
    file=$module
    if [ "$module" = items ]; then file=collections; fi
    cells standard-library "| \`$module." > "$tmp/rows"
    while IFS= read -r row; do
        example=$(cell "$row" 3)
        name=${example#"$module".}; name=${name%%(*}
        signature=$(cell "$row" 1)
        actual=$(awk -v name="$name" '/^export unit / { on=$3==name; list=""; next }
            on && / out / { print name "(" list ")"; exit }
            on { sub(/:$/,"",$1); list=list (list == "" ? "" : ", ") $1 }' "std/$file.nave")
        [ "$signature" = "$actual" ] || { echo "$signature should be $actual" >&2; exit 1; }
        type=$(awk -v name="$name" '/^export unit / { on=$3==name } on && / out / { print $2; exit }' "std/$file.nave")
        case $type in Maybe*|Result*) type=core.$type;; esac
        evaluate "$type" "$example" "$(cell "$row" 4)"
        echo "$file $name" >> "$tmp/documented"
        rows=$((rows+1))
    done < "$tmp/rows"
done
for file in text math collections core; do
    sed -n "s/^export unit /$file /p" "std/$file.nave"
done | sort > "$tmp/exported"
sort "$tmp/documented" | diff - "$tmp/exported"

# Built-in operations: operation, type, example, result.
sed -n '/^## Built-in operations/,/^## Modules/p' docs/language.md | grep '^| `' > "$tmp/rows"
while IFS= read -r row; do
    evaluate "$(cell "$row" 2)" "$(cell "$row" 3)" "$(cell "$row" 4)"
    rows=$((rows+1))
done < "$tmp/rows"

# Error messages: compile-time statements, then run-time Int expressions.
sed -n '/^| Statement | Message/,/^$/p' docs/language.md | grep '^| `' > "$tmp/rows"
while IFS= read -r row; do
    statement=$(cell "$row" 1)
    case $statement in
        '=>'*) printf 'unit Main\n    out Int\n    %s\nend\n' "$statement";;
        *) printf 'unit Main\n    out Int\n    %s\n    => 0\nend\n' "$statement";;
    esac > "$tmp/row.nave"
    if "$nave" check "$tmp/row.nave" > /dev/null 2> "$tmp/err"; then echo "$statement compiles" >&2; exit 1; fi
    [ "$(cat "$tmp/err")" = "nave: $tmp/row.nave:3: $(cell "$row" 2)" ] ||
        { echo "$statement: $(cat "$tmp/err")" >&2; exit 1; }
    rows=$((rows+1))
done < "$tmp/rows"
sed -n '/^| Expression | Message/,/^$/p' docs/language.md | grep '^| `' > "$tmp/rows"
while IFS= read -r row; do
    printf 'unit Main\n    out Int\n    => %s\nend\n' "$(cell "$row" 1)" > "$tmp/row.nave"
    status=0
    "$nave" run "$tmp/row.nave" > /dev/null 2> "$tmp/err" || status=$?
    [ "$status" = 1 ]
    [ "$(cat "$tmp/err")" = "nave:$tmp/row.nave:3: $(cell "$row" 2)" ]
    rows=$((rows+1))
done < "$tmp/rows"
[ "$programs" -ge 25 ] && [ "$rows" -ge 90 ]
echo "$programs documented programs and $rows table examples passed"
