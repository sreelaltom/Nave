#!/bin/sh
# toJson, rows as records, values for statements, and => value and fail, on both backends.
set -eu
nave=$PWD/build/nave
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cp -r std "$tmp/std"
cd "$tmp"
both() {
    for backend in native c; do
        "$nave" run main.nave --backend "$backend" > actual
        diff expected actual || { echo "$backend differs" >&2; exit 1; }
    done
}
cat > task.nave <<'P'
import "std/core.nave" as core

export record Task
    id: Int
    title: Text
    done: Bool
    score: Decimal
    note: core.MaybeText
    tags: List[Text]
end
P
cat > main.nave <<'P'
import "std/core.nave" as core
import "std/json.nave" as json
import "std/sqlite.nave" as sqlite
import "task.nave" as tasks

record Small
    title: Text
    done: Bool
end

record Near
    x: Decimal
end

record Point
    x: Decimal
    near: List[Near]
end

# The fields are in another order than in the libraries.
record ResultTasks
    error: Text
    ok: Bool
    value: List[tasks.Task]
end

unit Add
    db: sqlite.Database
    task: tasks.Task
    uses files
    out core.ResultInt
    if task.title == ""
        => fail "no " + "title"
    end
    do try sqlite.Run(db, "INSERT INTO t (title, done, score, note) VALUES (?, ?, ?, ?)", [task.title, task.done, task.score, task.note])
    => sqlite.LastId(db)
end

unit All
    db: sqlite.Database
    table: Text
    done: Bool
    uses files
    out ResultTasks
    var values = [sqlite.OfInt(0)]
    set values = []
    set values = append(values, done)
    let rows = try sqlite.Query(db, "SELECT * FROM " + table + " WHERE done = ? ORDER BY id", values) else fail "broken: " + error
    var found = List[tasks.Task]()
    for row in rows
        set found = append(found, tasks.Task(row, tags: ["a\"b", "é\n\\"]))
    end
    => found
end

unit Small1
    db: sqlite.Database
    uses files
    out Text
    let rows = try sqlite.Query(db, "SELECT title, done, 5 AS more FROM t", []) else error
    => toJson(List[Small](rows)) + toJson(Small(rows[0], title: "x"))
end

unit Columns
    db: sqlite.Database
    uses files
    out Text
    let rows = try sqlite.Query(db, "SELECT note FROM t ORDER BY id", []) else error
    => toJson(List[core.MaybeText](rows))
end

unit Count
    db: sqlite.Database
    uses files
    out core.ResultInt
    let rows = try sqlite.Query(db, "SELECT COUNT(*) FROM t", [])
    => List[Int](rows)[0]
end

unit Nothing
    out core.ResultText
    => ""
end

unit Decimals
    out List[Decimal]
    => [1, 2]
end

unit Main
    uses files
    out Text
    let db = try sqlite.Open(":memory:") else error
    do try sqlite.Script(db, "CREATE TABLE t (id INTEGER PRIMARY KEY, title TEXT, done INTEGER, score REAL, note TEXT)") else error
    let none = Add(db, tasks.Task(0, "", false, 0, core.NoneText(), []))
    let first = try Add(db, tasks.Task(0, "Tea", false, 1, core.NoneText(), [])) else error
    let second = try Add(db, tasks.Task(0, "Bread", true, 1.5, core.SomeText("n"), tags: [])) else error
    let found = try All(db, "t", true) else error
    let broken = All(db, "missing", true)
    let small = Small1(db)
    let columns = Columns(db)
    let count = Count(db)
    let point = Point(1.0 / 3, [Near(1e300 * 1e10), Near(-2)])
    let lines = [toJson(none), toJson(ids: [first, second], tasks: found), broken.error, small, columns, toJson(count), toJson(point), toJson("\t\r\n\"\\/"), toJson(Nothing()), toJson(Decimals()), toJson(a: json.Raw("[1]"), b: [[true], []])]
    => joinText(lines, "\n")
end
P
cat > expected <<'E'
{"ok":false,"value":0,"error":"no title"}
{"ids":[1,2],"tasks":[{"id":2,"title":"Bread","done":true,"score":1.5,"note":"n","tags":["a\"b","é\n\\"]}]}
broken: no such table: missing
[{"title":"Tea","done":false},{"title":"Bread","done":true}]{"title":"x","done":false}
[null,"n"]
{"ok":true,"value":2,"error":""}
{"x":0.33333333333333331,"near":[{"x":null},{"x":-2}]}
"\t\r\n\"\\/"
{"ok":true,"value":"","error":""}
[1,2]
{"a":[1],"b":[[true],[]]}
E
# [[true], []] has lists of two types, so it needs one.
if "$nave" check main.nave 2> actual; then echo "expected a list error" >&2; exit 1; fi
grep -q "toJson needs a list with a type" actual
sed -i 's/b: \[\[true\], \[\]\]/b: List[List[Bool]]([true], [])/' main.nave
both

# Conversions stay out of contexts, and a changed field shows the lines that write or read it.
"$nave" context main.nave > context
"$nave" context main.nave --deps >> context
"$nave" context main.nave --unit Add --edit >> context
"$nave" context main.nave --unit tasks.Task --edit > record
if grep -q "__nave\|OfInt(" context record; then echo "context shows generated units" >&2; exit 1; fi
grep -q "All: set found = append(found, tasks.Task(row" record
grep -q "Main: .*toJson(ids:" record

# Rows that do not fit stop the program with the place.
stops() {
    cat > main.nave <<P
import "std/core.nave" as core
import "std/sqlite.nave" as sqlite

record Small
    title: Text
    done: Bool
end

unit Main
    uses files
    out Text
    let db = try sqlite.Open(":memory:") else error
    let rows = try sqlite.Query(db, "$1", []) else error
    => toJson($2)
end
P
    for backend in native c; do
        if "$nave" run main.nave --backend "$backend" > actual 2>&1; then echo "$1 should stop" >&2; exit 1; fi
        echo "nave: main.nave:14: $3" | diff - actual || { echo "$backend differs" >&2; exit 1; }
    done
}
stops "SELECT 'a' AS title" "List[Small](rows)" "column done is missing"

stops "SELECT NULL AS title, 1 AS done" "Small(rows[0])" "column title is null, not text"
stops "SELECT 'a' AS title, 2 AS done" "Small(rows[0])" "column done is 2, not bool"
stops "SELECT 1, 2" "List[Int](rows)" "the rows need one column, not 2"

refused() {
    cat > main.nave <<P
import "std/core.nave" as core
import "std/sqlite.nave" as sqlite

record Tagged
    title: Text
    tags: List[Text]
end

record Two
    values: List[sqlite.Value]
end

unit Maybe
    row: sqlite.Row
    found: core.ResultInt
    out $1
    $2
end

unit Main
    out Int
    => 1
end
P
    if "$nave" check main.nave 2> actual; then echo "expected: $3" >&2; exit 1; fi
    echo "nave: main.nave:17: $3" | diff - actual
}
refused Text '=> fail "no"' 'fail needs an output with ok and error, such as core.ResultText, not Text'
refused core.ResultInt '=> fail 5' 'fail expects Text, got Int'
refused core.ResultInt '=> "text"' 'expected core.ResultInt, got Text'
refused core.ResultBool '=> found.ok' 'a Bool could be meant as value or as ok, return a whole core.ResultBool or use fail'
refused core.ResultText 'let n = try found else "no"' 'else after try gives a failure here, write else fail and a text, or a whole core.ResultText'
refused core.ResultInt 'let n = fail "no"' 'fail must follow => or else'
refused Tagged '=> Tagged(row)' 'no column can hold List[Text], so name the field: Tagged(row, tags: ...)'
refused Tagged '=> Tagged(row, tag: [])' 'Tagged has no field tag: Tagged(title: Text, tags: List[Text])'
refused Tagged '=> Tagged(row, tags: [1])' 'Tagged field tags expects List[Text], got List[Int]'
refused Two '=> Two([1, row])' 'Two field values expects List[sqlite.Value], got a list of Int and sqlite.Row'
refused Text '=> toJson()' 'toJson needs a value, or names and values for an object'
refused Text '=> toJson([])' 'toJson needs a list with a type'
refused Text '=> toJson(a: 1, 2)' 'toJson takes one value, or a name for every value to write an object'
refused Text '=> toJson(a: 1, a: 2)' 'name a is given twice'
refused Int 'let x = []' 'empty list needs a type, such as List[Int]()'
refused Int 'let x = [1, row]' 'list expects Int, got sqlite.Row'
refused Int 'let x = [[1], []]' 'list expects List[Int], got an empty list'
refused Int 'let x = [[], []]' 'this list needs a type, such as List[List[Int]](...)'
echo "Conversion tests passed"
