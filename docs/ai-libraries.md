# Input, files, time and data for AI models

Read this after the [AI guide](ai-guide.md) when a program needs these libraries. `T` stands for a type, and `ResultT` is a record with `ok`, `value: T` and `error`.

```nave
import "../std/fs.nave" as fs
import "../std/io.nave" as io
import "../std/json.nave" as json

# Every unit on the way to an effect needs the uses line.
unit Name
    path: Text
    uses files
    out Text
    let file = fs.Read(path)
    if not file.ok
        => file.error
    end
    let parsed = json.Parse(file.value)
    let name = json.TextAt(parsed.value, "user.name")
    if not parsed.ok or not name.ok
        => "no name"
    end
    => name.value
end

unit Main
    uses console, files
    out Text
    do io.WriteLine("Loading")
    => Name("missing.json")
end
```

- `io.nave`, uses console: `Write(text)`, `WriteLine(text)`, `WriteError(text)` (give Bool), `ReadLine()`, `ReadAll()` (give ResultText). After the last line, `ok` is false.
- `io.nave`, uses files: `OpenRead(path)`, `OpenWrite(path)`, `OpenAppend(path)` give `ResultStream`, whose `value` is a `Stream` for `NextLine(stream)` (ResultText), `Send(stream, text)` and `Close(stream)` (ResultBool).
- `fs.nave`, uses files: `Read(path)` (ResultText), `Write(path, content)`, `Append(path, content)`, `Size(path)` (each ResultInt, in bytes), `ReadBytes(path)` (`encoding.ResultBytes`), `WriteBytes(path, bytes)` (ResultInt), `Exists(path)`, `IsFile(path)`, `IsDirectory(path)` (Bool), `ListNames(path)` (`ResultNames`, value `List[Text]`, sorted names without the directory), `MakeDirectory(path)`, `Remove(path)`, `Rename(source, target)`, `Copy(source, target)` (each ResultText). The last two and `MakeDirectory` fail when the target exists. Without `uses`: `JoinPath(first, second)`, `FileName(path)`, `Parent(path)`, `Extension(path)` (".txt").
- `time.nave`: `Now()` (Int milliseconds since 1970, UTC), `Steady()` (nanoseconds, for elapsed time) and `Sleep(duration)` use clock. `Seconds(count)`, `Minutes(count)`, `Hours(count)`, `Days(count)` give milliseconds. `ToDate(moment)` and `FromDate(date)` (ResultInt) convert the record `Date(year, month, day, hour, minute, second, millisecond)`. `FormatMoment(moment)` gives "2027-01-02T03:04:05.000Z" and `ParseMoment(value)` (ResultInt) reads it or "2027-01-02" and rejects impossible dates. `FormatDuration(duration)`, `Weekday(moment)` (1 is Monday), `IsLeapYear(year)`, `DaysInMonth(year, month)`.
- `json.nave`: `Parse(source)` gives `ok`, `value: Document`, `error`. `TextAt(document, path)`, `IntAt(document, path)`, `DecimalAt(document, path)`, `BoolAt(document, path)` give a `ResultT` for a path such as "items.0.price". A Document has `nodes`, each with `kind: Text` (object, array, text, number, bool, null), `key` and `value: Text`. `Children(document, position)` gives the positions in an object or array, 0 being the root. `Find(document, path)` and `Member(document, position, name)` give a MaybeInt position. To create JSON, each giving Text without spaces: `Object(fields)` with `List[json.Field]` of `Field(name, json)`, `Array(values)`, `Quote(value)` for a Text, `toText` for a number or Bool, `Write(document, position)`.
- `exact.nave`, exact base-10 `Number(units, places)`, so 12.50 is `Number(1250, 2)`: `Of(units, places)`, `Parse(value)` (`ResultNumber`), `Show(value)`, `Add(a, b)`, `Subtract(a, b)`, `Multiply(a, b)`, `Divide(a, b, places)`, `Round(value, places)`, `Compare(a, b)` (-1, 0, 1), `ToDecimal(value)`. `Parse` keeps the places as written, `Add` keeps the larger number of places, and `Round` adds zeros when needed. Halves round to the even digit. Overflow stops the program.
- `encoding.nave`, bytes are `List[Int]`: `ToUtf8(text)`, `FromUtf8(bytes)`, `CodePoints(text)`, `FromCodePoints(codes)`, `ToHex(bytes)`, `FromHex(text)`, `ToBase64(bytes)`, `FromBase64(text)`. The `From` units give a result to check.
