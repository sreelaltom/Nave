#!/bin/sh
# try with and without else, on both backends.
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
cat > main.nave <<'P'
import "std/collections.nave" as items
import "std/core.nave" as core
import "std/io.nave" as io
import "std/json.nave" as json
import "std/sqlite.nave" as sqlite
import "std/text.nave" as text

record Point
    x: Int
    name: Text
end

# The fields are in another order than in the libraries.
record ResultPoint
    value: Point
    ok: Bool
    others: List[Point]
    scale: Decimal
    error: Text
end

record Count
    ok: Bool
    found: Int
    error: Text
end

unit ToPoint
    given: Text
    out ResultPoint
    let x = try text.ParseInt(given)
    do try text.ParseInt("0" + given)
    => ResultPoint(Point(x, "p"), true, [Point(1, "a")], 1.5, "")
end

unit Sum
    parts: List[Text]
    out core.ResultInt
    var total = 0
    for part in parts
        set total = total * 10
        let number = try text.ParseInt(part)
        set total = total + number
    end
    => core.OkInt(total)
end

# Counts how often it is called.
unit Loud
    ok: Bool
    uses console
    out Count
    do io.WriteLine("called")
    => Count(ok, 7, "quiet else \"error\"")
end

unit Whole
    ok: Bool
    uses console
    out Text
    let count = try Loud(ok) else "failed: " + error
    => "found " + toText(count.found)
end

unit Named
    error: Int
    given: Text
    out Text
    let number = try text.ParseInt(given) else Show(error: "named", given: " else ")
    var first = ""
    set first = try FirstLetter(given) else "empty"
    => toText(number + error) + first
end

unit FirstLetter
    given: Text
    out core.MaybeText
    if given == ""
        => core.NoneText()
    end
    => core.SomeText(splitText(given, "")[0])
end

unit Show
    error: Text
    given: Text
    out Text
    => error + given
end

# The else part can call the unit again.
unit Shrink
    given: Text
    out Int
    let number = try text.ParseInt(given) else Shrink(text.Slice(given, 1, size(given)))
    => number
end

unit Change
    database: sqlite.Database
    second: Int
    uses files
    out core.ResultInt
    do try sqlite.Run(database, "INSERT INTO t VALUES (?)", [sqlite.OfInt(1)])
    do try sqlite.Run(database, "INSERT INTO t VALUES (?)", [sqlite.OfInt(second)])
    => core.OkInt(second)
end

unit Store
    database: sqlite.Database
    second: Int
    uses files
    out core.ResultInt
    do try sqlite.Begin(database)
    let changed = Change(database, second)
    do try sqlite.Finish(database, changed.ok)
    => changed
end

unit Rows
    database: sqlite.Database
    uses files
    out Text
    let rows = try sqlite.Query(database, "SELECT n FROM t", List[sqlite.Value]()) else error
    => toText(size(rows))
end

unit Databases
    uses files
    out List[Text]
    let database = try sqlite.Open(":memory:") else [error]
    do try sqlite.Script(database, "CREATE TABLE t (n INTEGER UNIQUE)") else [error]
    let failed = Store(database, 1)
    let none = Rows(database)
    let stored = Store(database, 2)
    let two = Rows(database)
    let again = sqlite.Finish(database, false)
    do sqlite.Close(database)
    => [failed.error, none, toText(stored.value), two, again.error]
end

unit Lists
    out List[Text]
    let document = try json.Parse("{\"a\": [1, -2], \"b\": [\"x\"], \"c\": [1, \"x\"], \"d\": [1.5], \"e\": []}") else [error]
    let a = try json.IntsAt(document, "a") else [error]
    let b = try json.TextsAt(document, "b") else [error]
    let e = json.IntsAt(document, "e")
    let problems = [json.IntsAt(document, "c").error, json.IntsAt(document, "d").error, json.TextsAt(document, "").error, json.TextsAt(document, "z").error]
    => items.Concat([toText(a[0] + a[1]), b[0], toText(e.ok), toText(size(e.value))], problems)
end

unit Main
    uses console, files
    out Text
    let point = ToPoint("12")
    let bad = ToPoint("q")
    let empty = bad.value.name + toText(bad.value.x) + toText(size(bad.others)) + toText(bad.scale) + toText(bad.ok)
    do io.WriteLine(toText(point.value.x) + point.value.name + "|" + bad.error + "|" + empty)
    do io.WriteLine(toText(Sum(["4", "5"]).value) + "|" + Sum(["4", "z", "y"]).error)
    let yes = Whole(true)
    let no = Whole(false)
    do io.WriteLine(yes + "|" + no)
    do io.WriteLine(Named(1, "20") + "|" + Named(1, "") + "|" + toText(Shrink("ab12")))
    let databases = Databases()
    do io.WriteLine(joinText(databases, "|"))
    => joinText(Lists(), "|")
end
P
cat > expected <<'P'
12p|not a whole number: q|000false
45|not a whole number: z
called
called
found 7|failed: quiet else "error"
212|named else |12
UNIQUE constraint failed: t.n|0|2|2|cannot rollback - no transaction is active
-1|x|true|0|c.1 is text, not number|not a whole number: 1.5| is object, not array|z is missing
P
both
NAVE_GC_STRESS=3 "$nave" run main.nave --backend native | diff expected -
# Each statement gives the message, in a unit that returns the type.
rejected() {
    printf 'import "std/core.nave" as core\nimport "std/text.nave" as text\nimport "std/collections.nave" as items\nunit Main\n    error: Int\n    out %s\n    %s\n    => %s\nend\n' "$1" "$2" "$3" > main.nave
    if "$nave" check main.nave > actual 2>&1; then echo "accepted: $2" >&2; exit 1; fi
    head -1 actual > actual.first
    echo "main.nave:7: $4" | diff - actual.first
}
result='core.OkInt(1)'
rejected Text 'let x = try text.ParseInt("1")' '""' 'try needs else here, because Text has no ok and error to pass the failure on'
rejected core.ResultInt 'let x = try items.MinimumInt([1])' "$result" 'try needs else here, because core.MaybeInt has no ok and error to pass on'
rejected core.ResultInt 'let x = try 5' "$result" 'try needs a record with an ok or present field, got Int'
rejected core.ResultInt 'let x = try' "$result" 'try needs a call that can fail'
rejected core.ResultInt 'let x = try text.ParseInt("1") else' "$result" 'else after try needs the value to return'
rejected core.ResultInt 'let x = 1 + try text.ParseInt("1")' "$result" 'try must start the right side of let, var, set or do'
rejected core.ResultInt 'let try = 1' "$result" 'invalid or reserved name try'
rejected Text 'let x = try text.ParseInt("1") else 5' '""' 'expected Text, got Int'
rejected Text 'let x = try text.ParseInt("1") else "a" + error' '""' 'duplicate value error'
rejected Text 'let x = try items.MinimumInt([1]) else "a" + message' '""' 'unknown value message'
rejected core.ResultInt '=> try text.ParseInt("1")' "$result" '=> cannot use try, return the result itself or take its value with let first'
echo "Failure handling checks passed"
