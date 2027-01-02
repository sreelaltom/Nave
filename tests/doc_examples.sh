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
for doc in getting-started language standard-library interoperability; do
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
            (cd "$tmp" && "$nave" run "$program" --backend "$backend" $args) > "$tmp/actual" 2> "$tmp/err" ||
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
import "std/encoding.nave" as encoding
import "std/io.nave" as io
import "std/fs.nave" as fs
import "std/net.nave" as net
import "std/url.nave" as url
import "std/http.nave" as http
import "std/sqlite.nave" as sqlite
import "std/time.nave" as time
import "std/json.nave" as json
import "std/exact.nave" as exact
import "std/crypto.nave" as crypto
import "std/postgres.nave" as postgres
import "std/mysql.nave" as mysql
import "std/accounts.nave" as accounts
'
# Table cells are separated by " | " and wrapped in backquotes.
cells() { awk -F ' \\| ' -v tag="$2" 'index($0,tag) { print }' "docs/$1.md" | grep '^| `' || true; }
cell() { printf '%s\n' "$1" | awk -F ' \\| ' -v n="$2" '{ c=$n; sub(/^\| /,"",c); sub(/ \|$/,"",c); gsub(/^`|`$/,"",c); print c }'; }
evaluate() {
    before=
    case $2 in
        *accounts.*opened.value*) before='let opened = sqlite.Open(":memory:")
    let made = accounts.Setup(opened.value)
    let ann = accounts.Register(opened.value, "ann", "correct horse")
    let token = accounts.Login(opened.value, "ann", "correct horse")';;
        *mysql.*) before='let opened = mysql.Open("mysql://me@localhost/shop")
    let database = opened.value';;
        *postgres.*) before='let opened = postgres.Open("postgres://me@localhost/shop")
    let database = opened.value';;
        *document*) before='let parsed = json.Parse("{\"a\": {\"b\": [1, 2.5, true, \"x\"]}}")
    let document = parsed.value';;
        *opened.value*|*'(row'*) before='let opened = sqlite.Open("shop.db")
    let made = sqlite.Script(opened.value, "CREATE TABLE items (name TEXT, price REAL, sold INTEGER); INSERT INTO items VALUES ('"'Tea', 2.5, 1"')")
    let rows = sqlite.Query(opened.value, "SELECT * FROM items", List[sqlite.Value]())
    let row = rows.value[0]';;
        *request.value*) before='let server = http.Listen("127.0.0.1", 0)
    let request = http.Next(server.value)';;
        *certificate*) before='let certificate = ""
    let key = ""';;
        *server.value*) before='let server = http.Listen("127.0.0.1", 0)';;
        *listener.value*) before='let listener = net.Listen("127.0.0.1", 0)';;
        *connection.value*) before='let connection = net.Connect("127.0.0.1", 80)';;
        *file.value*) before='let file = io.OpenRead("notes.txt")';;
        *log.value*) before='let log = io.OpenAppend("log.txt")';;
    esac
    case $before in *postgres.Open*|*mysql.Open*) set -- "$1" "$2" "$3" '    uses network, clock
';; *accounts.*) set -- "$1" "$2" "$3" '    uses files, clock
';; *sqlite.Open*) set -- "$1" "$2" "$3" '    uses files
';; esac
    printf '%sunit Main\n%s    out %s\n    %s\n    => %s\nend\n' "$imports" "${4:-}" "$1" "$before" "$2" > "$tmp/row.nave"
    # A result in words cannot be compared.
    if [ "$3" = words ]; then "$nave" check "$tmp/row.nave" > /dev/null; return; fi
    rm -rf "$tmp/files"
    mkdir -p "$tmp/files/logs"
    printf 'one\ntwo\n' > "$tmp/files/notes.txt"
    actual=$(cd "$tmp/files" && "$nave" run "$tmp/row.nave" --backend native)
    [ "$actual" = "$3" ] || { echo "$2 gives $actual, documented as $3" >&2; exit 1; }
}

# Library rows: unit, behavior, example, result. The unit gives the result type.
rows=0
: > "$tmp/documented"
for module in text math items core encoding io fs net url http time json sqlite exact crypto accounts postgres mysql; do
    file=$module
    if [ "$module" = items ]; then file=collections; fi
    cells standard-library "| \`$module." > "$tmp/rows"
    while IFS= read -r row; do
        example=$(cell "$row" 3)
        signature=$(cell "$row" 1)
        name=${signature%%(*}
        case $example in *"$module.$name("*) ;; *) echo "$signature has no example" >&2; exit 1;; esac
        actual=$(awk -v name="$name" '/^export unit / { on=$3==name; list=""; next }
            on && /^ +uses / { next }
            on && / out / { print name "(" list ")"; exit }
            on { sub(/:$/,"",$1); list=list (list == "" ? "" : ", ") $1 }' "std/$file.nave")
        [ "$signature" = "$actual" ] || { echo "$signature should be $actual" >&2; exit 1; }
        # The outermost call of the example decides its type.
        outer=${example#"$module".}; outer=${outer%%(*}
        type=$(awk -v name="$outer" '/^export unit / { on=$3==name } on && / out / { print $2; exit }' "std/$file.nave")
        case ${row##*' | '} in '`'*'` |') expected=$(cell "$row" 4);; *) expected=words;; esac
        # The result shows the type of a generic unit.
        case $type in
            T|'List[T]') case ${expected#[} in [0-9-]*) type=${type%T*}Int${type#*T};; *) type=${type%T*}Text${type#*T};; esac;;
        esac
        case $type in Int|Decimal|Bool|Text|'List[Int]'|'List[Text]'|*.*) ;; List*) type="List[$module.${type#List?}";; *) type=$module.$type;; esac
        uses=$(awk -v name="$name" '/^export unit / { on=$3==name } on && /^ +uses / && $2 != "nothing" { print; exit } on && / out / { exit }' "std/$file.nave")
        evaluate "$type" "$example" "$expected" "${uses:+$uses
}"
        echo "$file $name" >> "$tmp/documented"
        rows=$((rows+1))
    done < "$tmp/rows"
done
for file in text math collections core encoding io fs net url http time json sqlite exact crypto accounts postgres mysql; do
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
sed -n '/^| Statement | Message | Correction/,/^$/p' docs/language.md | grep '^| `' > "$tmp/rows"
while IFS= read -r row; do
    statement=$(cell "$row" 1)
    case $statement in
        '=>'*|return*) printf 'unit Main\n    out Int\n    %s\nend\n' "$statement";;
        *) printf 'unit Main\n    out Int\n    %s\n    => 0\nend\n' "$statement";;
    esac > "$tmp/row.nave"
    if "$nave" check "$tmp/row.nave" > /dev/null 2> "$tmp/err"; then echo "$statement compiles" >&2; exit 1; fi
    [ "$(head -1 "$tmp/err" | cut -d: -f3-)" = " $(cell "$row" 2)" ] && [ "$(sed -n 's/^+ *//p' "$tmp/err")" = "$(cell "$row" 3)" ] ||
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
[ "$programs" -ge 28 ] && [ "$rows" -ge 220 ]
echo "$programs documented programs and $rows table examples passed"
