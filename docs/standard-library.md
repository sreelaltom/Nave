# Standard library

The standard library is a set of modules in the `std` directory. They are written in Nave on top of a small set of [runtime operations](interoperability.md#runtime-operations).

- [Text](#text) searches, splits, trims, pads and formats text.
- [Math](#math) rounds, limits and combines numbers.
- [Collections](#collections) searches, slices, sorts and generates lists.
- [Core](#core) represents values that may be absent and results that may fail.
- [Encoding](#encoding) converts between Text, bytes, hexadecimal and Base64.
- [IO](#io) reads standard input, writes to the console and works with open files.
- [FS](#fs) reads, writes and manages files and directories, and handles paths.
- [HTTP](#http) answers and sends HTTP requests.
- [URL](#url) splits, escapes and builds URLs and queries.
- [Net](#net) connects programs over TCP.
- [Time](#time) reads clocks and converts dates and durations.
- [JSON](#json) parses and writes JSON.
- [SQLite](#sqlite) stores and searches data in a database file.
- [Postgres](#postgres) works with a PostgreSQL server.
- [MySQL](#mysql) works with a MySQL or MariaDB server. Both share `wire.nave`, which programs do not need.
- [Crypto](#crypto) hashes, signs, checks passwords and gives random values.
- [Accounts](#accounts) keeps users and logins for a server.
- [Exact](#exact) calculates with exact base-10 numbers, such as amounts of money.

Units marked with a capability, such as `files`, reach outside the program. A unit that calls them needs a matching `uses` line. See [Capabilities](language.md#capabilities).

Import a module by a path that starts with `std/`, such as `"std/text.nave"`, from any folder. A path relative to your file works too. Named imports such as `"std.text"` are not available.

```nave
import "std/collections.nave" as items
import "std/math.nave" as math
import "std/text.nave" as text

unit Main
    out Text
    var rows = List[Text]()
    for n in items.SortInt([144, 2, 10])
        let root = text.FormatDecimal(math.Sqrt(n), 2)
        set rows = append(rows, text.Format("{} has root {}", [toText(n), root]))
    end
    => text.JoinLines(rows)
end
```

```output
2 has root 1.41
10 has root 3.16
144 has root 12.00
```

The examples in the tables use each module's name for its import, except `items` for collections. They run in a directory that holds `notes.txt`, with the two lines `one` and `two`, and an empty directory `logs`. Results in words, not code, depend on the moment or need input. The test suite runs every example and checks that every library unit has one.

Most units for lists are [generic](language.md#generic-units) and work for every type. Records cannot be generic, so optional values and results exist separately for types such as `Int` and `Text`.

## Text

Positions and lengths count Unicode code points and start at zero.

| Unit | Behavior | Example | Result |
| --- | --- | --- | --- |
| `IsEmpty(text)` | Whether the text is empty | `text.IsEmpty("")` | `true` |
| `Contains(text, part)` | Whether the part occurs. An empty part always does | `text.Contains("nave", "av")` | `true` |
| `StartsWith(text, prefix)` | Whether the text begins with the prefix | `text.StartsWith("nave", "na")` | `true` |
| `EndsWith(text, suffix)` | Whether the text ends with the suffix | `text.EndsWith("nave", "na")` | `false` |
| `IndexOf(text, part)` | Position of the first match, or -1 | `text.IndexOf("héllo", "l")` | `2` |
| `Count(text, part)` | Matches that do not overlap. An empty part gives 0 | `text.Count("banana", "an")` | `2` |
| `Slice(text, start, length)` | Part of the text. Positions outside it are ignored | `text.Slice("héllo", 1, 3)` | `éll` |
| `Replace(text, old, new)` | Replaces every match. An empty `old` changes nothing | `text.Replace("a-b-c", "-", "+")` | `a+b+c` |
| `Trim(text)` | Removes spaces, tabs and line breaks at both ends | `text.Trim("  a b ")` | `a b` |
| `TrimStart(text)` | Removes them at the start | `text.TrimStart("  ab")` | `ab` |
| `TrimEnd(text)` | Removes them at the end | `text.TrimEnd("ab  ")` | `ab` |
| `Split(text, separator)` | Pieces between separators, including empty ones | `text.Split("a,,b", ",")` | `[a, , b]` |
| `Lines(text)` | Splits at newlines | `text.Lines("x\ny")` | `[x, y]` |
| `Characters(text)` | Splits into code points | `text.Characters("né")` | `[n, é]` |
| `Join(values, separator)` | Joins with a separator between elements | `text.Join(["a", "b"], ", ")` | `a, b` |
| `JoinLines(values)` | Joins with newlines and adds none at the end | `text.JoinLines(["a"])` | `a` |
| `Surround(text, before, after)` | Adds text on both sides | `text.Surround("x", "<", ">")` | `<x>` |
| `Repeat(text, count)` | Repeats the text. A count below 1 gives empty text | `text.Repeat("ab", 3)` | `ababab` |
| `PadLeft(text, width, fill)` | Fills on the left up to a width. Longer text is unchanged | `text.PadLeft("7", 3, "0")` | `007` |
| `PadRight(text, width, fill)` | Fills on the right up to a width | `text.PadRight("ab", 5, ".")` | `ab...` |
| `Format(template, values)` | Replaces each `{}` with the next Text. Missing values leave `{}`, extra ones are ignored | `text.Format("{} of {}", ["1", "9"])` | `1 of 9` |
| `FormatDecimal(value, places)` | Writes a fixed number of decimal places | `text.FormatDecimal(2.5, 2)` | `2.50` |
| `ParseInt(text)` | Reads digits with an optional `-`. Anything else, or a number too large, is an error | `text.ParseInt("-42")` | `{ok: true, value: -42, error: }` |
| `ParseDecimal(text)` | Reads forms such as `12`, `-0.5` and `1e3` | `text.ParseDecimal("2.5x")` | `{ok: false, value: 0, error: not a number: 2.5x}` |

To build long text, append pieces to a list and join them once, since each `+` copies the whole text. Case conversion and regular expressions are not included.

## Math

| Unit | Behavior | Example | Result |
| --- | --- | --- | --- |
| `MinInt(a, b)` | Smaller value | `math.MinInt(3, -4)` | `-4` |
| `MaxInt(a, b)` | Larger value | `math.MaxInt(3, -4)` | `3` |
| `ClampInt(value, low, high)` | Limits a value. Expects `low <= high` | `math.ClampInt(20, 0, 10)` | `10` |
| `AbsInt(value)` | Absolute value. The minimum Int is unchanged | `math.AbsInt(-4)` | `4` |
| `SignInt(value)` | -1, 0 or 1 | `math.SignInt(-4)` | `-1` |
| `IsEven(value)` | Whether 2 divides the value | `math.IsEven(-2)` | `true` |
| `IsOdd(value)` | Whether 2 does not divide it | `math.IsOdd(4)` | `false` |
| `ModInt(value, divisor)` | Remainder with the divisor's sign, unlike `%` | `math.ModInt(-7, 3)` | `2` |
| `GcdInt(a, b)` | Greatest common divisor | `math.GcdInt(12, 18)` | `6` |
| `LcmInt(a, b)` | Least common multiple | `math.LcmInt(4, 6)` | `12` |
| `PowInt(base, exponent)` | Power, wrapping on overflow. A negative exponent gives 0 | `math.PowInt(2, 10)` | `1024` |
| `MinDecimal(a, b)` | Smaller value | `math.MinDecimal(1.5, 2)` | `1.5` |
| `MaxDecimal(a, b)` | Larger value | `math.MaxDecimal(1.5, 2)` | `2` |
| `ClampDecimal(value, low, high)` | Limits a value | `math.ClampDecimal(5, 0, 1.5)` | `1.5` |
| `AbsDecimal(value)` | Absolute value | `math.AbsDecimal(-2.5)` | `2.5` |
| `Floor(value)` | Whole Decimal at or below | `math.Floor(-1.5)` | `-2` |
| `Ceil(value)` | Whole Decimal at or above | `math.Ceil(-1.5)` | `-1` |
| `Round(value)` | Nearest whole Decimal. Halves move away from zero | `math.Round(2.5)` | `3` |
| `Truncate(value)` | Drops the fraction | `math.Truncate(-1.9)` | `-1` |
| `PowDecimal(base, exponent)` | Power with an Int exponent, which may be negative | `math.PowDecimal(2, -2)` | `0.25` |
| `Sqrt(value)` | Square root. Negative input gives NaN | `math.Sqrt(9)` | `3` |
| `PowReal(base, exponent)` | Power with a Decimal exponent | `math.PowReal(9, 0.5)` | `3` |
| `Exp(value)` | e to a power | `math.Exp(0)` | `1` |
| `Log(value)` | Natural logarithm. 0 gives -inf, negative input NaN | `math.Log(1)` | `0` |
| `Log10(value)` | Base-10 logarithm | `math.Log10(1000)` | `3` |
| `Sin(angle)` | Sine of an angle in radians | `math.Sin(0)` | `0` |
| `Cos(angle)` | Cosine | `math.Cos(0)` | `1` |
| `Tan(angle)` | Tangent | `math.Tan(0)` | `0` |
| `Atan(value)` | Angle with this tangent | `math.Atan(1)` | `0.7853981633974483` |
| `Atan2(y, x)` | Angle of the point (x, y), from -pi to pi | `math.Atan2(1, -1)` | `2.356194490192345` |

`MinDecimal` and `MaxDecimal` return the second argument when either is NaN. `Sqrt` uses Newton's method, so the last digit may differ from a correctly rounded result. `ModInt` stops the program when the divisor is zero. The units from `PowReal` on call the C mathematics library, `libm.so.6`. Random numbers are not included.

## Collections

| Unit | Behavior | Example | Result |
| --- | --- | --- | --- |
| `RangeInt(start, stop)` | Integers from `start`, not including `stop` | `items.RangeInt(0, 4)` | `[0, 1, 2, 3]` |
| `SumInt(values)` | Sum, wrapping on overflow | `items.SumInt([4, -2, 7])` | `9` |
| `SortInt(values)` | Ascending order | `items.SortInt([3, 1, 2])` | `[1, 2, 3]` |
| `SortText(values)` | Ascending order of code points, so capital letters come first | `items.SortText(["b", "a", "C"])` | `[C, a, b]` |
| `MinimumInt(values)` | Smallest value as a `MaybeInt` | `items.MinimumInt([3, 1])` | `{present: true, value: 1}` |
| `MaximumInt(values)` | Largest value as a `MaybeInt` | `items.MaximumInt([3, 1])` | `{present: true, value: 3}` |
| `Contains(values, item)` | Whether the item occurs | `items.Contains([1, 2], 2)` | `true` |
| `IndexOf(values, item)` | Position of the first match, or -1 | `items.IndexOf(["a", "b"], "b")` | `1` |
| `Count(values, item)` | Number of matches | `items.Count([1, 2, 1], 1)` | `2` |
| `First(values, otherwise)` | First element, or the other value when there is none | `items.First([4, 5], 0)` | `4` |
| `Last(values, otherwise)` | Last element, or the other value when there is none | `items.Last(List[Text](), "none")` | `none` |
| `Concat(first, second)` | Joins two lists | `items.Concat([1], [2, 3])` | `[1, 2, 3]` |
| `Reverse(values)` | Reverse order | `items.Reverse(["a", "b"])` | `[b, a]` |
| `Slice(values, start, length)` | Part of a list. Positions outside it are ignored | `items.Slice([1, 2, 3, 4], 1, 2)` | `[2, 3]` |
| `Distinct(values)` | Keeps the first of each value | `items.Distinct([2, 1, 2])` | `[2, 1]` |
| `SortBy(values, keys)` | The values in ascending order of their keys, numbers or texts in a list of the same length. Equal keys keep the order of their values | `items.SortBy(["a", "b", "c"], [3, 1, 2])` | `[b, c, a]` |

The units from `Contains` on are [generic](language.md#generic-units) and work for lists of any type. `Contains`, `IndexOf`, `Count` and `Distinct` compare with `==`, so they need Int, Decimal, Bool or Text. `Distinct` compares every pair, so it suits short lists. To sort records, collect the field to sort by in a list and give it to `SortBy`.

To read a `MaybeInt`, check `present` or give a fallback with `core.OrInt`.

```nave
import "std/collections.nave" as items
import "std/core.nave" as core

unit Main
    out Text
    let largest = items.MaximumInt([3, 8, 5])
    let none = items.MaximumInt(List[Int]())
    => toText(core.OrInt(largest, -1)) + " and " + toText(core.OrInt(none, -1))
end
```

```output
8 and -1
```

## Core

Nave has no null value. These records stand for a value that may be absent or an operation that may fail.

| Record | Fields |
| --- | --- |
| `MaybeInt`, `MaybeText` | `present: Bool`, `value` |
| `ResultInt`, `ResultText`, `ResultDecimal`, `ResultBool` | `ok: Bool`, `value`, `error: Text` |

| Unit | Behavior | Example | Result |
| --- | --- | --- | --- |
| `SomeInt(value)` | A present value | `core.SomeInt(42)` | `{present: true, value: 42}` |
| `SomeText(value)` | The same for Text | `core.SomeText("a")` | `{present: true, value: a}` |
| `NoneInt()` | An absent value | `core.NoneInt()` | `{present: false, value: 0}` |
| `NoneText()` | The same for Text | `core.NoneText()` | `{present: false, value: }` |
| `OrInt(item, fallback)` | The value, or the fallback when absent | `core.OrInt(core.NoneInt(), 7)` | `7` |
| `OrText(item, fallback)` | The same for Text | `core.OrText(core.SomeText("a"), "b")` | `a` |
| `OkInt(value)` | A successful result | `core.OkInt(5)` | `{ok: true, value: 5, error: }` |
| `OkText(value)` | The same for Text | `core.OkText("a")` | `{ok: true, value: a, error: }` |
| `ErrInt(error)` | A failed result with a message | `core.ErrInt("too big")` | `{ok: false, value: 0, error: too big}` |
| `ErrText(error)` | The same for Text | `core.ErrText("empty")` | `{ok: false, value: , error: empty}` |
| `OkDecimal(value)` | The same for Decimal | `core.OkDecimal(1.5)` | `{ok: true, value: 1.5, error: }` |
| `ErrDecimal(error)` | The same for Decimal | `core.ErrDecimal("no")` | `{ok: false, value: 0, error: no}` |
| `OkBool(value)` | The same for Bool | `core.OkBool(false)` | `{ok: true, value: false, error: }` |
| `ErrBool(error)` | The same for Bool | `core.ErrBool("no")` | `{ok: false, value: false, error: no}` |

Return a result when the caller should decide what to do about a failure.

```nave
import "std/core.nave" as core

unit Divide
    a: Int
    b: Int
    out core.ResultInt
    if b == 0
        => core.ErrInt("cannot divide by zero")
    end
    => core.OkInt(a / b)
end

unit Show
    result: core.ResultInt
    out Text
    if result.ok
        => toText(result.value)
    end
    => "Error: " + result.error
end

unit Main
    out List[Text]
    => [Show(Divide(9, 2)), Show(Divide(1, 0))]
end
```

```output
[4, Error: cannot divide by zero]
```

Check `ok` or `present` before using `value`, which is zero or empty otherwise. The records are public and can be constructed directly, so a program can build inconsistent values.

## Encoding

Bytes are a `List[Int]` with values from 0 to 255. Writing bytes uses the low eight bits of other values. `ResultBytes` has the fields `ok: Bool`, `value: List[Int]` and `error: Text`.

| Unit | Behavior | Example | Result |
| --- | --- | --- | --- |
| `CodePoints(text)` | Unicode code points | `encoding.CodePoints("né")` | `[110, 233]` |
| `FromCodePoints(codes)` | Text for code points. 0, surrogates and values above 1114111 are errors | `encoding.FromCodePoints([78, 97])` | `{ok: true, value: Na, error: }` |
| `ToUtf8(text)` | UTF-8 bytes | `encoding.ToUtf8("né")` | `[110, 195, 169]` |
| `FromUtf8(bytes)` | Text for UTF-8 bytes. Invalid and null bytes are errors | `encoding.FromUtf8([195, 169])` | `{ok: true, value: é, error: }` |
| `ToHex(bytes)` | Two lower-case digits for each byte | `encoding.ToHex([0, 255])` | `00ff` |
| `FromHex(text)` | Bytes for digits in either case | `encoding.FromHex("0A")` | `{ok: true, value: [10], error: }` |
| `ToBase64(bytes)` | Standard Base64 with padding | `encoding.ToBase64([104, 105])` | `aGk=` |
| `FromBase64(text)` | Bytes for padded Base64 without spaces | `encoding.FromBase64("aGk=")` | `{ok: true, value: [104, 105], error: }` |

`FromBase64` accepts unused bits that are not zero, as many decoders do. Each byte takes eight bytes of memory in a list, so these units suit small and medium data.

## IO

The first group needs `uses console` and the second, for open files, `uses files`. Text is UTF-8. In the examples, `file` is the result of `io.OpenRead("notes.txt")` and `log` of `io.OpenAppend("log.txt")`.

| Unit | Behavior | Example | Result |
| --- | --- | --- | --- |
| `Write(text)` | Writes to standard output. Gives false when writing fails | `io.Write("a")` | Writes a, then gives true |
| `WriteLine(text)` | Adds a line break | `io.WriteLine("a")` | Writes a line, then gives true |
| `WriteError(text)` | Writes a line to standard error | `io.WriteError("a")` | Writes a line, then gives true |
| `ReadLine()` | The next line of standard input, without `\n` or `\r\n` | `io.ReadLine()` | The line as a ResultText |
| `ReadAll()` | The rest of standard input | `io.ReadAll()` | The input as a ResultText |
| `OpenRead(path)` | Opens a file for reading | `io.OpenRead("no.txt")` | `{ok: false, value: {id: 0}, error: no.txt: No such file or directory}` |
| `OpenWrite(path)` | Creates or replaces a file | `io.OpenWrite("new.txt")` | `{ok: true, value: {id: 1}, error: }` |
| `OpenAppend(path)` | Adds to the end of a file, or creates it | `io.OpenAppend("log.txt")` | `{ok: true, value: {id: 1}, error: }` |
| `NextLine(stream)` | The next line of an open file | `io.NextLine(file.value)` | `{ok: true, value: one, error: }` |
| `Send(stream, text)` | Writes to an open file. An error may only appear when it is closed | `io.Send(log.value, "a")` | `{ok: true, value: true, error: }` |
| `Close(stream)` | Writes what remains and closes the file | `io.Close(log.value)` | `{ok: true, value: true, error: }` |

`ReadLine` and `NextLine` give the error `end of input` after the last line. At most 64 files can be open at once. Files left open are written and closed when the program ends normally.

```nave
import "std/io.nave" as io

unit Longest
    file: io.Stream
    best: Text
    uses files
    out Text
    let line = io.NextLine(file)
    if not line.ok
        => best
    else if size(line.value) > size(best)
        => Longest(file, line.value)
    end
    => Longest(file, best)
end

unit Main
    uses console, files
    out Text
    let made = io.OpenWrite("words.txt")
    let sent = io.Send(made.value, "tea\ncoffee\nmilk\n")
    let closed = io.Close(made.value)
    if not made.ok or not sent.ok or not closed.ok
        => "cannot write"
    end
    do io.WriteLine("Written")
    let file = io.OpenRead("words.txt")
    => Longest(file.value, "")
end
```

```output
Written
coffee
```

## FS

Units above `JoinPath` need `uses files`. Paths are relative to the working directory. Errors name the path and the reason given by the system.

| Unit | Behavior | Example | Result |
| --- | --- | --- | --- |
| `Read(path)` | A whole UTF-8 file | `fs.Read("no.txt")` | `{ok: false, value: , error: no.txt: No such file or directory}` |
| `Write(path, content)` | Creates or replaces a file. Gives the number of bytes | `fs.Write("new.txt", "é")` | `{ok: true, value: 2, error: }` |
| `Replace(path, content)` | Replaces a file in one step, so that a crash leaves the old content or the new. Gives the path | `fs.Replace("notes.txt", "x")` | `{ok: true, value: notes.txt, error: }` |
| `Append(path, content)` | Adds to the end of a file, or creates it | `fs.Append("notes.txt", "x")` | `{ok: true, value: 1, error: }` |
| `ReadBytes(path)` | A whole file as `encoding.ResultBytes` | `fs.ReadBytes("notes.txt")` | `{ok: true, value: [111, 110, 101, 10, 116, 119, 111, 10], error: }` |
| `WriteBytes(path, bytes)` | Creates or replaces a file | `fs.WriteBytes("new.bin", [0, 255])` | `{ok: true, value: 2, error: }` |
| `Exists(path)` | Whether something is at the path | `fs.Exists("no.txt")` | `false` |
| `IsFile(path)` | Whether it is a regular file | `fs.IsFile("notes.txt")` | `true` |
| `IsDirectory(path)` | Whether it is a directory | `fs.IsDirectory("logs")` | `true` |
| `Size(path)` | Size in bytes | `fs.Size("notes.txt")` | `{ok: true, value: 8, error: }` |
| `ListNames(path)` | Names in a directory in byte order, as a `ResultNames` with a `List[Text]` value | `fs.ListNames(".")` | `{ok: true, value: [logs, notes.txt], error: }` |
| `MakeDirectory(path)` | Creates one directory. Gives the path | `fs.MakeDirectory("logs")` | `{ok: false, value: , error: logs: File exists}` |
| `Remove(path)` | Deletes a file or an empty directory. Gives the path | `fs.Remove("logs")` | `{ok: true, value: logs, error: }` |
| `Rename(source, target)` | Moves within a file system. Fails if the target exists. Gives the target | `fs.Rename("notes.txt", "old.txt")` | `{ok: true, value: old.txt, error: }` |
| `Copy(source, target)` | Copies a file. Fails if the target exists. Gives the target | `fs.Copy("notes.txt", "logs")` | `{ok: false, value: , error: notes.txt to logs: destination already exists}` |
| `JoinPath(first, second)` | Joins with one slash. An absolute second part replaces the first | `fs.JoinPath("logs", "a.txt")` | `logs/a.txt` |
| `FileName(path)` | The part after the last slash | `fs.FileName("logs/a.txt")` | `a.txt` |
| `Parent(path)` | The part before the last slash | `fs.Parent("logs/a.txt")` | `logs` |
| `Extension(path)` | The last dot of the name and what follows | `fs.Extension("logs/a.txt")` | `.txt` |

`Write` replaces a file in place, so a crash or a full disk can leave it incomplete. Use `Replace` when that matters. It writes to the path with `.part` added, waits until the system has stored the content, and then renames it. `Read` loads the whole file. Use [IO](#io) to read a large file line by line, which only keeps the lines that the program still uses.

## HTTP

A server waits for requests with `Next` and answers each one with `Respond`. Units that wait or send need `uses network`. The others only calculate.

| Record | Fields |
| --- | --- |
| `Request` | `method`, `path` and `query` (Text, as sent, without the `?`), `headers`, `body: Text`, and `id` for the library |
| `Response` | `status: Int`, `headers`, `body: Text` |
| `Header` | `name: Text`, `value: Text`. Received names have small letters, and received values have no surrounding spaces |
| `Server` | `id`, `port: Int`, and `limit: Int`, the largest request body in bytes, first 1048576 |
| `Call` | `method`, `url`, `headers`, `body`, `timeout: Int` in milliseconds, and `limit: Int`, the largest response body in bytes |

`ResultServer`, `ResultRequest` and `ResultResponse` have the fields `ok`, `value` and `error`. In the examples, `server` is the result of `http.Listen("127.0.0.1", 0)` and `request` of `http.Next(server.value)`.

| Unit | Behavior | Example | Result |
| --- | --- | --- | --- |
| `Listen(host, port)` | Starts a server. Host `127.0.0.1` accepts only this computer and `0.0.0.0` accepts all. Port 0 lets the system choose | `http.Listen("127.0.0.1", 0)` | The server as a `ResultServer` |
| `ListenSecure(host, port, certificate, key)` | The same for HTTPS. `certificate` and `key` are the contents of PEM files, see [HTTPS](#serve-https) | `http.ListenSecure("0.0.0.0", 443, certificate, key)` | The server as a `ResultServer` |
| `Workers(server, count)` | Goes on as `count` processes that share the requests, or as one for each processor when `count` is 0. See [workers](#several-requests-at-once) | `http.Workers(server.value, 300)` | `{ok: false, value: false, error: the number of workers is not from 0 to 256}` |
| `Next(server)` | Waits for a complete request from any client. Fails only when the server cannot go on | `http.Next(server.value)` | The request as a `ResultRequest` |
| `Respond(request, response)` | Sends the answer. Gives false when the client has gone or the request was answered before | `http.Respond(request.value, http.Reply(200, "hi"))` | Sends a response, then gives true |
| `Close(server)` | Stops the server and closes its connections | `http.Close(server.value)` | Stops, then gives true |
| `QueryOf(request, name)` | The first decoded value of a name in the query, as a `MaybeText` | `http.QueryOf(http.Request(1, "GET", "/find", "q=a+b", List[http.Header](), ""), "q")` | `{present: true, value: a b}` |
| `CookieOf(request, name)` | The value of a cookie that the client sent, as a `MaybeText` | `http.CookieOf(http.Request(1, "GET", "/", "", [http.Header("cookie", "a=1; b=2")], ""), "b")` | `{present: true, value: 2}` |
| `HeaderOf(headers, name)` | The first header with a name in any case, as a `MaybeText` | `http.HeaderOf([http.Header("accept", "text/html")], "Accept")` | `{present: true, value: text/html}` |
| `Reply(status, body)` | A response with plain text | `http.Reply(200, "hi")` | `{status: 200, headers: [{name: Content-Type, value: text/plain; charset=utf-8}], body: hi}` |
| `ReplyJson(status, json)` | A response with a finished JSON document | `http.ReplyJson(404, "{}")` | `{status: 404, headers: [{name: Content-Type, value: application/json}], body: {}}` |
| `EscapeHtml(value)` | Makes text from outside safe as a part of an HTML page or of an attribute in quotes | `http.EscapeHtml("<b>Tom & 'Jo'</b>")` | `&lt;b&gt;Tom &amp; &#39;Jo&#39;&lt;/b&gt;` |
| `WithHeader(response, name, value)` | Adds a header | `http.WithHeader(http.Response(303, List[http.Header](), ""), "Location", "/")` | `{status: 303, headers: [{name: Location, value: /}], body: }` |
| `Get(url)` | Requests a URL. Every status is `ok: true` | `http.Get("http://127.0.0.1:8080/")` | The response as a `ResultResponse` |
| `PostJson(url, json)` | Sends a JSON document | `http.PostJson("http://127.0.0.1:8080/", "{}")` | The response as a `ResultResponse` |
| `NewCall(method, url)` | A request to change before `Send`, with a timeout of 30 seconds and a limit of 10 MB | `http.NewCall("PUT", "http://a.example/")` | `{method: PUT, url: http://a.example/, headers: [], body: , timeout: 30000, limit: 10485760}` |
| `Send(outgoing)` | Sends a `Call` and waits for the response | `http.Send(http.Call(http.NewCall("PUT", "http://127.0.0.1:8080/"), body: "x", timeout: 5000))` | The response as a `ResultResponse` |

A server is a unit that returns a call to itself and passes its state along. Decide on the answer in a unit without `uses`, as it can be tested without a server.

```nave args="true"
import "std/http.nave" as http

unit Route
    request: http.Request
    visits: Int
    out http.Response
    if request.path == "/"
        => http.Reply(200, "Visit " + toText(visits))
    end
    => http.Reply(404, "Not found")
end

unit Serve
    server: http.Server
    visits: Int
    uses network
    out Text
    let request = http.Next(server)
    if not request.ok
        => request.error
    end
    do http.Respond(request.value, Route(request.value, visits))
    => Serve(server, visits + 1)
end

unit Main
    test: Bool
    uses network
    out Text
    if test
        let request = http.Request(0, "GET", "/", "", List[http.Header](), "")
        => Route(request, 3).body
    end
    let server = http.Listen("127.0.0.1", 8080)
    if not server.ok
        => server.error
    end
    => Serve(server.value, 1)
end
```

```output
Visit 3
```

The [example backend](../examples/backend) is a larger server, with a JSON API that keeps its data in an [SQLite](#sqlite) database.

What the library does by itself:

- It keeps connections open between requests, accepts chunked bodies, answers `Expect: 100-continue`, and adds `Content-Length` and `Connection`. Responses to `HEAD` have no body.
- It refuses requests that are not valid, with status 400, 417, 501 or 505, and closes the connection. This includes messages that another program could read differently, such as two lengths or line feeds without a carriage return. Bodies over the limit get 413, and a first line and headers of more than 32 KB get 431.
- A slow client does not delay the others. A request that takes longer than 30 seconds to arrive gets 408, and connections that are idle for 60 seconds are closed. Up to 1,000 connections can be open, and the one that has been idle longest makes room for a new one. When all of them are in the middle of a request, new clients are turned away.
- `Respond` answers 500 and gives false when a header has an invalid name or a line break in its value, so text from a client cannot add headers.

### Serve HTTPS

`ListenSecure` takes the contents of the certificate and key files, so reading them stays visible as `uses files`. Everything else is the same as with `Listen`.

```nave
import "std/fs.nave" as fs
import "std/http.nave" as http

unit Serve
    server: http.Server
    uses network
    out Text
    let request = try http.Next(server) else error
    do http.Respond(request, http.Reply(200, "Hello"))
    => Serve(server)
end

unit Main
    uses files, network
    out Text
    let certificate = try fs.Read("fullchain.pem") else error
    let key = try fs.Read("privkey.pem") else error
    let server = try http.ListenSecure("0.0.0.0", 443, certificate, key) else error
    => Serve(server)
end
```

The certificate comes first in its file, followed by those that lead to one that browsers know. Authorities such as Let's Encrypt give such a file with the name `fullchain.pem`. The key must have no password. For a test on your own computer, `openssl req -x509 -newkey rsa:2048 -nodes -days 30 -subj /CN=localhost -keyout privkey.pem -out fullchain.pem` makes both, and `curl --cacert fullchain.pem https://localhost` accepts them.

Clients need TLS 1.2 or 1.3. A client that sends plain HTTP to this port, or a damaged message, only loses its own connection. Ports below 1024 need a permission from the system, for example `sudo setcap cap_net_bind_service=+ep ./program` on Linux.

### Several requests at once

One process answers one request after another, so a slow calculation or query delays the others. `Workers` divides the work between several processes, which the computer runs at the same time. Call it after `Listen` and before opening a database:

```nave
import "std/http.nave" as http
import "std/sqlite.nave" as sqlite

unit Serve
    server: http.Server
    database: sqlite.Database
    uses files, network
    out Text
    let request = try http.Next(server) else error
    let rows = sqlite.Query(database, "SELECT count(*) AS tasks FROM tasks", [])
    do http.Respond(request, http.Reply(200, toText(size(rows.value))))
    => Serve(server, database)
end

unit Main
    uses files, network
    out Text
    let server = try http.Listen("127.0.0.1", 8080) else error
    do try http.Workers(server, 4) else error
    let database = try sqlite.Open("tasks.db") else error
    => Serve(server, database)
end
```

- What follows `Workers` runs in each process with its own values, so a count or cache in one is not seen by the others. Keep what they share in a database.
- The first worker runs alone until it waits for a request, so it can create tables. When it fails before that, the program ends with its message.
- A worker that fails later only loses its own connections. The program writes the error and starts another one.
- When `Serve` ends in one worker, all end. They also end when the program is stopped.
- Each worker can have 1,000 connections open. A connection stays with its worker, so a slow request still delays others from the same connection.
- With SQLite, run `PRAGMA journal_mode = WAL` once through `sqlite.Script`. Then reading and writing do not wait for each other.

### Libraries and certificates

For `https://`, the client and server use OpenSSL. The computer that runs the program needs the library `libssl.so.3`, which is the package `libssl3` or `libssl3t64` on Debian and Ubuntu. Programs that only use `http://` do not need it. A server that the client asks must use TLS 1.2 or 1.3 and have a valid certificate for its host from an authority that the computer trusts. This cannot be turned off. To trust another authority, such as one for tests, give its file when starting the program, as in `SSL_CERT_FILE=ca.pem ./program`. The error names the reason, for example `a.example:443: the certificate was refused: certificate has expired`. A response that was cut off is an error.

### Limits

- A server reads its certificate once, at the start. Start it again after the certificate was renewed.
- The client does not follow redirects.
- Bodies and headers are UTF-8 text without null characters. Images and other binary uploads get status 400, and a client gets an error for such a response.
- Requests are answered one after another in each process. Use [workers](#several-requests-at-once) so that a long calculation does not delay all clients.
- A program cannot react to being stopped, for example with Ctrl+C. Store data before answering, in a database or with `fs.Replace`.
- There is no support for compression, HTTP/2 or WebSocket. The client opens a connection for each request and does not follow redirects. Looking up a host name can take longer than the timeout.

## URL

| Unit | Behavior | Example | Result |
| --- | --- | --- | --- |
| `Segments(path)` | The decoded parts of a path. `/` has none. Invalid escapes stay as written | `url.Segments("/tasks/a%20b")` | `[tasks, a b]` |
| `ParseQuery(query)` | The decoded pairs of a query, as `Parameter` records. A plus is a space | `url.ParseQuery("a=1&b=x+y")` | `[{name: a, value: 1}, {name: b, value: x y}]` |
| `BuildQuery(parameters)` | The opposite | `url.BuildQuery([url.Parameter("q", "a b&c")])` | `q=a%20b%26c` |
| `Encode(value)` | Escapes everything but letters, digits and `-._~` | `url.Encode("a/é")` | `a%2F%C3%A9` |
| `Decode(value)` | Replaces escapes. Incomplete ones and bytes that are not text are errors | `url.Decode("a%2Fb")` | `{ok: true, value: a/b, error: }` |
| `Parse(url)` | Splits an `http` or `https` URL. The port defaults to 80 or 443, and a fragment is dropped | `url.Parse("http://a.example:8080/b?c=d")` | `{ok: true, value: {scheme: http, host: a.example, port: 8080, target: /b?c=d}, error: }` |

A decoded segment can contain `/` or be `..`, so check it before using it in a file path.

## Net

TCP connections for other protocols. Every unit needs `uses network`. In the examples, `listener` is the result of `net.Listen("127.0.0.1", 0)` and `connection` of `net.Connect("127.0.0.1", 80)`.

| Unit | Behavior | Example | Result |
| --- | --- | --- | --- |
| `Connect(host, port)` | Connects to a server, as a `ResultConnection` | `net.Connect("127.0.0.1", 80)` | The connection, or an error when nothing listens there |
| `Secure(connection, host)` | Encrypts a connection with TLS before anything was received, and checks the certificate of the server as [HTTP](#http) does. Gives the same connection as a `ResultConnection` | `net.Secure(connection.value, "a.example")` | The connection, or an error that says what is wrong |
| `Listen(host, port)` | Waits for clients at a port, as a `ResultListener`. Port 0 lets the system choose | `net.Listen("127.0.0.1", 0)` | The listener and its port |
| `Accept(listener, timeout)` | The next client, or the error `timed out` after so many milliseconds | `net.Accept(listener.value, 1000)` | The connection as a `ResultConnection` |
| `Receive(connection)` | The text that has arrived, at most 64 KB | `net.Receive(connection.value)` | The text as a ResultText |
| `ReceiveLine(connection)` | One line without `\n` or `\r\n`, at most 1 MB | `net.ReceiveLine(connection.value)` | The line as a ResultText |
| `ReceiveBytes(connection)` | The bytes that have arrived, at most 64 KB, as `encoding.ResultBytes` | `net.ReceiveBytes(connection.value)` | The bytes |
| `Send(connection, text)` | Sends all of a text | `net.Send(connection.value, "a")` | `ok` as a ResultBool |
| `SendBytes(connection, bytes)` | Sends bytes | `net.SendBytes(connection.value, [0, 255])` | `ok` as a ResultBool |
| `Peer(connection)` | Address of the other side, such as `127.0.0.1` | `net.Peer(connection.value)` | The address |
| `Close(connection)` | Ends the connection. Gives false when it was closed before | `net.Close(connection.value)` | Whether it was open |
| `StopListening(listener)` | Accepts no more clients. Accepted ones stay connected | `net.StopListening(listener.value)` | `true` |

TCP is a stream, so `Receive` can give a part of what was sent or several parts together. Use lines or lengths to find where a message ends. The error is `end of input` when the other side has finished. Receiving, sending and connecting give up after 30 seconds. Change that with `net.Connection(connection, timeout: 5000)`. These units handle one connection at a time, so a server for several clients is easier to write with [HTTP](#http).

## Time

A moment is an Int with milliseconds since 1970-01-01 UTC, and a duration is an Int with milliseconds. `Date` has the Int fields `year`, `month`, `day`, `hour`, `minute`, `second` and `millisecond`.

| Unit | Behavior | Example | Result |
| --- | --- | --- | --- |
| `Now()` | The current moment. Needs `uses clock` | `time.Now()` | The moment as an Int |
| `Steady()` | Nanoseconds on a clock that only moves forward, for measuring elapsed time. Needs `uses clock` | `time.Steady()` | The reading as an Int |
| `Sleep(duration)` | Waits. Needs `uses clock` | `time.Sleep(5)` | `true` |
| `Seconds(count)` | Duration of seconds | `time.Seconds(2)` | `2000` |
| `Minutes(count)` | Duration of minutes | `time.Minutes(2)` | `120000` |
| `Hours(count)` | Duration of hours | `time.Hours(1)` | `3600000` |
| `Days(count)` | Duration of days | `time.Days(1)` | `86400000` |
| `ToDate(moment)` | Date and time of day in UTC | `time.ToDate(time.Days(365))` | `{year: 1971, month: 1, day: 1, hour: 0, minute: 0, second: 0, millisecond: 0}` |
| `FromDate(date)` | Moment of a date. Impossible dates are errors | `time.FromDate(time.Date(2023, 2, 29, 0, 0, 0, 0))` | `{ok: false, value: 0, error: no such date}` |
| `Weekday(moment)` | 1 for Monday to 7 for Sunday | `time.Weekday(0)` | `4` |
| `IsLeapYear(year)` | Whether February has 29 days | `time.IsLeapYear(1900)` | `false` |
| `DaysInMonth(year, month)` | Number of days | `time.DaysInMonth(2024, 2)` | `29` |
| `FormatMoment(moment)` | ISO 8601 in UTC, for the years 0 to 9999 | `time.FormatMoment(1500)` | `1970-01-01T00:00:01.500Z` |
| `ParseMoment(value)` | Reads that form, with or without milliseconds, or only a date | `time.ParseMoment("1970-01-02")` | `{ok: true, value: 86400000, error: }` |
| `FormatDuration(duration)` | Days, hours, minutes and seconds that are not zero | `time.FormatDuration(3723004)` | `1h 2m 3.004s` |

To add time to a moment, add a duration, as in `moment + time.Days(7)`. Time zones, local time and leap seconds are not included.

## JSON

`Parse` gives a `ResultDocument`, whose `value` is a `Document`. A Document holds `nodes`, a list of `Node` records in the order they appear, starting with the root at position 0. Its other field, `places`, holds the index of each node in the object or array around it, counted from 0. A Node has these fields.

| Field | Meaning |
| --- | --- |
| `kind: Text` | `object`, `array`, `text`, `number`, `bool` or `null` |
| `key: Text` | Its name in the object around it, otherwise empty |
| `value: Text` | The text, the number as written, `true`, `false` or `null`. Empty for objects and arrays |
| `parent: Int` | Position of the object or array around it, or -1 |

In the examples, `document` is the parsed value of `{"a": {"b": [1, 2.5, true, "x"]}}`.

| Unit | Behavior | Example | Result |
| --- | --- | --- | --- |
| `Parse(source)` | Reads one JSON value. Errors give the character position, counted from 1 | `json.Parse("[1, ]")` | `{ok: false, value: {nodes: [], places: []}, error: unexpected ] at character 5}` |
| `TextAt(document, path)` | The text at a path of names and array indexes | `json.TextAt(document, "a.b.3")` | `{ok: true, value: x, error: }` |
| `IntAt(document, path)` | A number without a fraction or exponent | `json.IntAt(document, "a.b.0")` | `{ok: true, value: 1, error: }` |
| `DecimalAt(document, path)` | A number as a binary Decimal | `json.DecimalAt(document, "a.b.1")` | `{ok: true, value: 2.5, error: }` |
| `BoolAt(document, path)` | true or false | `json.BoolAt(document, "a.c")` | `{ok: false, value: false, error: a.c is missing}` |
| `TextsAt(document, path)` | All texts of an array, as a `ResultTexts` with a `List[Text]` value | `json.TextsAt(document, "a.b")` | `{ok: false, value: [], error: a.b.0 is number, not text}` |
| `IntsAt(document, path)` | All numbers of an array without fractions or exponents, as a `ResultInts` | `json.IntsAt(document, "a")` | `{ok: false, value: [], error: a is object, not array}` |
| `Find(document, path)` | Position of the value at a path | `json.Find(document, "a.b")` | `{present: true, value: 2}` |
| `Member(document, position, name)` | Position of a named value in an object. The last one counts when a name repeats | `json.Member(document, 0, "z")` | `{present: false, value: 0}` |
| `Children(document, position)` | Positions of the values directly in an object or array | `json.Children(document, 2)` | `[3, 4, 5, 6]` |
| `Write(document, position)` | JSON for a value, without spaces | `json.Write(document, 2)` | `[1,2.5,true,"x"]` |
| `Raw(json)` | A record that [`toJson`](language.md#records-as-json) inserts unchanged, for finished JSON | `toJson(a: json.Raw("[1]"))` | `{"a":[1]}` |
| `Quote(value)` | JSON for a Text | `json.Quote("a\tb")` | `"a\tb"` |
| `Object(fields)` | JSON for an object. Each `Field` has a name and a value that is already JSON | `json.Object([json.Field("n", "1")])` | `{"n":1}` |
| `Array(values)` | JSON for an array of values that are already JSON | `json.Array(["1", json.Quote("a")])` | `[1,"a"]` |

To write JSON, use [`toJson`](language.md#records-as-json). `Object` and `Array` are for names that are only known while the program runs.

Names that contain a dot cannot be used in a path, so use `Member` for them. An index in a path, such as `orders.200.day`, is found quickly in an array of any length. A name is compared with each name of its object, so visit an object with very many names with `Children`. After a failed `Parse`, lookups find nothing. Keep amounts of money as JSON texts, or read the number as written from the node's `value` and pass it to `exact.Parse`. A null character, written `\u0000`, is an error because Text cannot hold it.

```nave
import "std/json.nave" as json

unit Main
    out Text
    let parsed = json.Parse("{\"items\": [{\"name\": \"Tea\", \"count\": 2}, {\"name\": \"Jam\", \"count\": 3}]}")
    let document = parsed.value
    let items = json.Find(document, "items")
    var names = List[Text]()
    var total = 0
    for item in json.Children(document, items.value)
        let name = json.Member(document, item, "name")
        set names = append(names, document.nodes[name.value].value)
    end
    let count = json.IntAt(document, "items.1.count")
    => toJson(names: names, last: count.value)
end
```

```output
{"names":["Tea","Jam"],"last":3}
```

## SQLite

Opens [SQLite](https://www.sqlite.org) database files. The computer that runs the program needs the library `libsqlite3.so.0`, which is the package `libsqlite3-0` on Debian and Ubuntu. Programs that do not open a database do not need it.

Write a `?` in the SQL for each value, and give the values in a list. Never join text from outside into the SQL, as it could change the statement. A Text, Int, Decimal or Bool can stand where a `Value` is expected, as in `[name, 5]`. An optional value such as `core.MaybeText` becomes its value or null. The `Of` units make the same values by name.

| Record | Fields |
| --- | --- |
| `Value` | `kind` is `int`, `decimal`, `text`, `bytes` or `null`, and says which of `number: Int`, `decimal: Decimal` and `text: Text` counts |
| `Row` | `columns: List[Text]` and `values: List[Value]`, in the same order |

`ResultDatabase` and `ResultRows` have the fields `ok`, `value` and `error`. In the examples, `opened` is the result of `sqlite.Open("shop.db")`, a database with the table `items` and the row `Tea`, 2.5, 1 in the columns `name`, `price` and `sold`. `row` is that row.

| Unit | Behavior | Example | Result |
| --- | --- | --- | --- |
| `Open(path)` | Opens or creates a database. `":memory:"` gives an empty one that is not stored | `sqlite.Open("logs")` | `{ok: false, value: {id: 0}, error: logs: unable to open database file}` |
| `Close(database)` | Closes it. Gives false when it was closed before | `sqlite.Close(opened.value)` | `true` |
| `Script(database, sql)` | Runs one or more statements without values, such as `CREATE TABLE` | `sqlite.Script(opened.value, "CREATE TABLE notes (name TEXT)")` | `{ok: true, value: true, error: }` |
| `Begin(database)` | Starts a transaction, whose changes are stored together | `sqlite.Begin(opened.value)` | `{ok: true, value: true, error: }` |
| `Finish(database, keep)` | Stores the changes since `Begin` when `keep` is true. Undoes them when it is false or storing fails. Without a `Begin` it gives an error | `sqlite.Finish(opened.value, true)` | `{ok: false, value: false, error: cannot commit - no transaction is active}` |
| `Run(database, sql, values)` | Runs one statement and gives the number of rows it changed | `sqlite.Run(opened.value, "UPDATE items SET price = ?", [3])` | `{ok: true, value: 1, error: }` |
| `Query(database, sql, values)` | Runs one statement and gives all its rows, as a `ResultRows` with a `List[Row]` value | `sqlite.Query(opened.value, "SELECT price FROM items WHERE name = ?", ["Jam"])` | `{ok: true, value: [], error: }` |
| `LastId(database)` | The id of the row that was inserted last, or 0 | `sqlite.LastId(opened.value)` | `1` |
| `TextOf(row, column)` | A text. Another kind or an unknown column is an error | `sqlite.TextOf(row, "name")` | `{ok: true, value: Tea, error: }` |
| `IntOf(row, column)` | An Int | `sqlite.IntOf(row, "price")` | `{ok: false, value: 0, error: price is decimal, not int}` |
| `DecimalOf(row, column)` | A Decimal. Also accepts an Int | `sqlite.DecimalOf(row, "price")` | `{ok: true, value: 2.5, error: }` |
| `BoolOf(row, column)` | A Bool, stored as 1 or 0 | `sqlite.BoolOf(row, "sold")` | `{ok: true, value: true, error: }` |
| `BytesOf(row, column)` | Bytes, as `encoding.ResultBytes` | `sqlite.BytesOf(row, "size")` | `{ok: false, value: [], error: size is missing}` |
| `IsNull(row, column)` | Whether the column holds null | `sqlite.IsNull(row, "name")` | `false` |
| `ValueOf(row, column)` | The value, with the kind `missing` for an unknown column | `sqlite.ValueOf(row, "sold")` | `{kind: int, number: 1, decimal: 0, text: }` |
| `OfText(value)` | A text | `sqlite.OfText("a")` | `{kind: text, number: 0, decimal: 0, text: a}` |
| `OfInt(value)` | An Int | `sqlite.OfInt(5)` | `{kind: int, number: 5, decimal: 0, text: }` |
| `OfDecimal(value)` | A Decimal | `sqlite.OfDecimal(0.5)` | `{kind: decimal, number: 0, decimal: 0.5, text: }` |
| `OfBool(value)` | 1 or 0, as SQLite has no Bool | `sqlite.OfBool(true)` | `{kind: int, number: 1, decimal: 0, text: }` |
| `OfBytes(bytes)` | Bytes, held as hexadecimal digits | `sqlite.OfBytes([0, 255])` | `{kind: bytes, number: 0, decimal: 0, text: 00ff}` |
| `Null()` | Null | `sqlite.Null()` | `{kind: null, number: 0, decimal: 0, text: }` |

```nave
import "std/core.nave" as core
import "std/sqlite.nave" as sqlite

# The changes that belong together. A failure leaves this unit at once.
unit Change
    database: sqlite.Database
    source: Text
    target: Text
    amount: Int
    uses files
    out core.ResultInt
    do try sqlite.Run(database, "UPDATE stock SET count = count + ? WHERE name = ?", [amount, target])
    => sqlite.Run(database, "UPDATE stock SET count = count - ? WHERE name = ?", [amount, source])
end

# Both changes are stored, or none.
unit Move
    database: sqlite.Database
    source: Text
    target: Text
    amount: Int
    uses files
    out Text
    do try sqlite.Begin(database) else error
    let changed = Change(database, source, target, amount)
    do try sqlite.Finish(database, changed.ok) else error
    do try changed else "nothing moved. " + error
    => "moved " + toText(amount)
end

record Stock
    name: Text
    count: Int
end

unit Main
    uses files
    out Text
    let database = try sqlite.Open(":memory:") else error
    do try sqlite.Script(database, "CREATE TABLE stock (name TEXT, count INTEGER CHECK (count >= 0)); INSERT INTO stock VALUES ('shop', 5), ('store', 9)") else error
    var lines = List[Text]()
    let first = Move(database, "store", "shop", 4)
    let second = Move(database, "store", "shop", 40)
    set lines = append(append(lines, first), second)
    let rows = try sqlite.Query(database, "SELECT name, count FROM stock ORDER BY name", []) else error
    for stock in List[Stock](rows)
        set lines = append(lines, stock.name + " " + toText(stock.count))
    end
    => joinText(lines, "\n")
end
```

```output
moved 4
nothing moved. CHECK constraint failed: count >= 0
shop 9
store 5
```

### Rows as records

Call a record with a row to read each field from the column of the same name, or a list type with all rows.

| Expression | Result |
| --- | --- |
| `Stock(row)` | A `Stock` |
| `Stock(row, count: 0)` | A `Stock` whose `count` is not read |
| `List[Stock](rows)` | A `List[Stock]` from a `List[Row]` |
| `List[Text](rows)` | The texts of rows that have one column |

Fields can be Text, Int, Decimal, Bool, or a record such as `core.MaybeText`, which is absent when the column is null. Name all others. A missing column, or a column of another kind, stops the program with a message such as `nave: main.nave:12: column count is null, not int`, because the statement and the record do not fit together. Declare columns `NOT NULL`, use a `Maybe` record, or read a doubtful column with `IntOf` and its like.

### Details

- Each statement outside a transaction is stored by itself, which is slow for many changes. Put those between `Begin` and `Finish`. Keep the changes in a unit of their own, as above, so that a `try` in it cannot leave the transaction open.
- `Query` keeps all rows in memory. Use `LIMIT` for large tables.
- Foreign keys are checked. A statement waits up to 5 seconds while another program holds a lock, and then gives `database is locked`. A server answers no one else during that time.
- Name the columns in a `SELECT`, and use `AS` for calculated ones. When two columns have the same name, the first counts.
- Text that is not valid UTF-8 or holds a null character is read as `bytes`.
- A program can have 16 open databases. A change is lost if the program stops before `COMMIT`.
- Store amounts of money as an Int of cents, or as the text of an [exact](#exact) number.

## Postgres

Connects to a [PostgreSQL](https://www.postgresql.org) server over the network. The library is written in Nave and needs no PostgreSQL library. It is tested with PostgreSQL 18. It needs the OpenSSL libraries of [HTTP](#libraries-and-certificates) and [Crypto](#crypto) for the login.

Values, rows and the units that read them are those of [SQLite](#sqlite), so `sqlite.TextOf(row, "name")` and `List[Item](rows)` work the same way. Write `$1`, `$2` and so on in the SQL for the values.

`Database` has the field `timeout: Int`, the longest wait for an answer in milliseconds, which is 30000 at first. `postgres.Database(database, timeout: 5000)` changes it. In the examples, `database` is an open one.

| Unit | Behavior | Example | Result |
| --- | --- | --- | --- |
| `Open(url)` | Connects and logs in. Another computer is only reached with encryption and a valid certificate, unless the address ends with `?sslmode=disable` | `postgres.Open("postgres://ann:secret@localhost:5432/shop")` | The database as a `ResultDatabase` |
| `Close(database)` | Ends the connection. Gives false when it was closed before | `postgres.Close(database)` | Closes, then gives true |
| `Script(database, sql)` | Runs one or more statements without values | `postgres.Script(database, "CREATE TABLE notes (name TEXT)")` | Whether all worked, as a `ResultBool` |
| `Begin(database)` | Starts a transaction | `postgres.Begin(database)` | A `ResultBool` |
| `Finish(database, keep)` | Stores the changes since `Begin` when `keep` is true and every statement worked. Undoes them otherwise | `postgres.Finish(database, true)` | A `ResultBool` |
| `Run(database, sql, values)` | Runs one statement and gives the number of rows it changed | `postgres.Run(database, "UPDATE items SET price = $1", [3])` | A `ResultInt` |
| `Query(database, sql, values)` | Runs one statement and gives all its rows | `postgres.Query(database, "INSERT INTO items (name) VALUES ($1) RETURNING id", ["Tea"])` | The rows as a `sqlite.ResultRows` |

- An error holds the message of the server and its code, as in `duplicate key value violates unique constraint "items_name_key" (23505)`.
- Integer types become `int`, `NUMERIC` and floating-point types `decimal`, `BOOLEAN` 1 or 0, and `BYTEA` bytes. All others, such as dates and JSON, become text. A `decimal` has about 16 digits. Write `price::text` in the SQL to get all digits of a `NUMERIC`, for example for [Exact](#exact).
- When an error starts with `connection lost`, the connection is closed. Open the database again, or let the program end and start again.
- A connection to this computer is not encrypted, unless the address ends with `?sslmode=require`.
- With [workers](#several-requests-at-once), open the database after `Workers`, so that each has its own connection.
- To trust the authority of a hosted database, give its file when starting the program, as in `SSL_CERT_FILE=ca.pem ./program`.
- `COPY` and notifications are not supported. Passwords with letters outside ASCII work when they are in the usual composed form.

## MySQL

Connects to a [MySQL](https://www.mysql.com) or [MariaDB](https://mariadb.org) server over the network. Like [Postgres](#postgres), the library is written in Nave, needs no MySQL library, and needs the OpenSSL libraries for the login. It is tested with MariaDB 11.8. The logins of MySQL 8 are only tested with a stand-in server that follows the protocol, not with a real MySQL server.

Values, rows and the units that read them are those of [SQLite](#sqlite). Write `?` in the SQL for each value. `Database` has the field `timeout: Int`, as for Postgres. In the examples, `database` is an open one.

| Unit | Behavior | Example | Result |
| --- | --- | --- | --- |
| `Open(url)` | Connects and logs in. Another computer is only reached with encryption and a valid certificate, unless the address ends with `?sslmode=disable` | `mysql.Open("mysql://ann:secret@localhost:3306/shop")` | The database as a `ResultDatabase` |
| `Close(database)` | Ends the connection. Gives false when it was closed before | `mysql.Close(database)` | Closes, then gives true |
| `Script(database, sql)` | Runs one or more statements without values | `mysql.Script(database, "CREATE TABLE notes (name TEXT)")` | Whether all worked, as a `ResultBool` |
| `Begin(database)` | Starts a transaction | `mysql.Begin(database)` | A `ResultBool` |
| `Finish(database, keep)` | Stores the changes since `Begin` when `keep` is true. Undoes them otherwise | `mysql.Finish(database, true)` | A `ResultBool` |
| `Run(database, sql, values)` | Runs one statement and gives the number of rows it changed | `mysql.Run(database, "UPDATE items SET price = ?", [3])` | A `ResultInt` |
| `Query(database, sql, values)` | Runs one statement and gives all its rows | `mysql.Query(database, "SELECT name FROM items WHERE price < ?", [5])` | The rows as a `sqlite.ResultRows` |
| `LastId(database)` | The id of the row that this connection inserted last, or 0 | `mysql.LastId(database)` | An `Int` |

- An error holds the message of the server and its number, as in `Duplicate entry 'Tea' for key 'name' (1062)`.
- After a statement that failed, the server still stores the others of the transaction. Give `Finish` the value `false` then, as in `mysql.Finish(database, result.ok)`. Statements such as `CREATE TABLE` store a transaction at once.
- `Run` counts the rows that an `UPDATE` found, even when they had the new value already.
- Integer types, `BOOL`, `YEAR` and `BIT` become `int`, `DECIMAL`, `FLOAT` and `DOUBLE` become `decimal`, and `BLOB` and `BINARY` bytes. All others, such as dates and JSON, become text. An integer larger than `Int` becomes a `decimal`. A `decimal` has about 16 digits. Write `CAST(price AS CHAR)` in the SQL to get all digits of a `DECIMAL`.
- Passwords of the kinds `mysql_native_password`, which MariaDB uses first, and `caching_sha2_password`, which MySQL 8 uses, work. `ed25519` and others do not.
- A statement with its values, and each row, can have up to 16 MB. `LOAD DATA LOCAL` is refused, because a server could use it to read files of this computer.
- Lost connections, workers and `SSL_CERT_FILE` work as for [Postgres](#postgres).

## Crypto

Hashes, signatures, passwords and random values. The calculations come from OpenSSL. The computer that runs the program needs the library `libcrypto.so.3`, which is part of the package `libssl3` or `libssl3t64` on Debian and Ubuntu, and the program stops with a message when it is missing. Units that end with `Hex` take bytes as hexadecimal digits with small letters, and [Encoding](#encoding) converts them.

| Unit | Behavior | Example | Result |
| --- | --- | --- | --- |
| `HashPassword(password)` | A text to store instead of a password, made with scrypt and a random salt. Takes about a quarter of a second and 32 MB, so that guessing is slow | `crypto.HashPassword("correct horse")` | Another text for each call |
| `CheckPassword(password, stored)` | Whether a password belongs to a text from `HashPassword`. Takes as long | `crypto.CheckPassword("correct horse", "unknown")` | `false` |
| `Random(bytes)` | 1 to 256 random bytes as hexadecimal digits, for tokens and keys that nobody can guess. Gives empty text for another number | `crypto.Random(32)` | 64 digits |
| `Same(first, second)` | Compares in a time that does not show how much is the same. Use it for tokens and signatures | `crypto.Same("a1", "a2")` | `false` |
| `Sha256(value)` | The SHA-256 hash of a text. It is too fast for passwords | `crypto.Sha256("abc")` | `ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad` |
| `Sign(key, value)` | A signature that only someone with the key can make, HMAC with SHA-256 | `crypto.Sign("key", "abc")` | `9c196e32dc0175f86f4b1cb89289d6619de6bee699e4c378e68309ed97a1a6ab` |
| `HashHex(algorithm, hex)` | The hash of bytes with `SHA256`, `SHA512`, `SHA1` or another algorithm that OpenSSL has. Gives empty text when it is unknown or the digits are not valid | `crypto.HashHex("SHA1", "00")` | `5ba93c9db0cff93f52b521d7420e43f6eda2784f` |
| `SignHex(key, hex)` | HMAC with SHA-256 of bytes | `crypto.SignHex("00", "ff")` | `4985f8759521234ca18940b2ed17fadf89364a4d07c7259ca1aa42942861a61e` |
| `XorHex(first, second)` | Combines two texts of digits with the same size bit by bit | `crypto.XorHex("0f", "ff")` | `f0` |
| `StretchHex(password, salt, rounds)` | A key of 32 bytes from a password, PBKDF2 with SHA-256 | `crypto.StretchHex("a", "00", 1000)` | `7a48f8f454871a5f66fafb01d31cc89883aabcdefa7ae9534f50f5f9370a4594` |

`Random` and `HashPassword` need `uses clock`, because their results differ between runs.

## Accounts

Users, passwords and logins for a server, kept in an [SQLite](#sqlite) database. It needs the libraries of SQLite and [Crypto](#crypto). `Setup` creates the tables `nave_users`, `nave_sessions` and `nave_attempts`, and other tables can refer to `nave_users(id)`.

`User` has the fields `id: Int` and `name: Text`, and `ResultUser` the fields `ok`, `value` and `error`. In the examples, `opened` is a database after `Setup`, in which `ann` has registered with the password `correct horse`, and `token` is the result of that login.

| Unit | Behavior | Example | Result |
| --- | --- | --- | --- |
| `Setup(database)` | Creates the tables when they are missing | `accounts.Setup(opened.value)` | `{ok: true, value: true, error: }` |
| `Register(database, name, password)` | Adds a user and gives the id. Names have 1 to 100 characters and passwords 8 to 200. Capital letters make no other name | `accounts.Register(opened.value, "Ann", "another horse")` | `{ok: false, value: 0, error: the name is taken}` |
| `Login(database, name, password)` | Checks a password and gives a token that proves who the client is for 30 days | `accounts.Login(opened.value, "ann", "wrong horse")` | `{ok: false, value: , error: wrong name or password}` |
| `UserOf(database, token)` | Who a token belongs to | `accounts.UserOf(opened.value, token.value)` | `{ok: true, value: {id: 1, name: ann}, error: }` |
| `Logout(database, token)` | Makes a token useless and gives the number of logins that ended | `accounts.Logout(opened.value, token.value)` | `{ok: true, value: 1, error: }` |
| `ChangePassword(database, user, old, password)` | Changes a password for someone who knows the old one, and ends all logins of the user | `accounts.ChangePassword(opened.value, accounts.User(1, "ann"), "correct horse", "short")` | `{ok: false, value: false, error: the password must have 8 to 200 characters}` |
| `SetPassword(database, user, password)` | The same without the old password, for example for an administrator | `accounts.SetPassword(opened.value, 1, "another horse")` | `{ok: true, value: true, error: }` |
| `Remove(database, user)` | Removes a user with all logins and gives the number of users removed | `accounts.Remove(opened.value, 1)` | `{ok: true, value: 1, error: }` |
| `TokenOf(request)` | The token from the cookie `session` or the header `Authorization: Bearer`, or empty text | `accounts.TokenOf(http.Request(1, "GET", "/", "", [http.Header("authorization", "Bearer a1")], ""))` | `a1` |
| `WithLogin(response, token)` | Adds a cookie that makes a browser send the token with each request | `accounts.WithLogin(http.Reply(200, "hi"), "a1")` | The response with a `Set-Cookie` header |
| `WithLogout(response)` | Makes the browser forget the token. Call `Logout` too | `accounts.WithLogout(http.Reply(200, "bye"))` | The response with a `Set-Cookie` header |

```nave
import "std/accounts.nave" as accounts
import "std/http.nave" as http
import "std/sqlite.nave" as sqlite

unit Route
    request: http.Request
    database: sqlite.Database
    uses files, clock
    out http.Response
    let user = try accounts.UserOf(database, accounts.TokenOf(request)) else http.Reply(401, "Log in first")
    => http.Reply(200, "Hello " + user.name)
end

unit Main
    uses files, clock
    out Text
    let database = try sqlite.Open(":memory:") else error
    do try accounts.Setup(database) else error
    do try accounts.Register(database, "ann", "correct horse") else error
    let token = try accounts.Login(database, "ann", "correct horse") else error
    let request = http.Request(0, "GET", "/", "", [http.Header("cookie", "session=" + token)], "")
    => Route(request, database).body
end
```

```output
Hello ann
```

[examples/accounts](../examples/accounts) is a server with registration, login and logout.

What the library does by itself:

- The database holds neither passwords nor tokens, only their hashes. Someone who reads it cannot log in with them.
- After ten wrong passwords, a name has one attempt each minute until an hour passes without any. This also holds for the owner of the name, so an attacker can delay a login. Logins that exist go on.
- An unknown name takes as long as a wrong password and gives the same error. `Register` does tell that a name is taken.
- The cookie cannot be read by scripts in the page, is not sent with changes that other sites start, and is only sent over `https://` or to the same computer. A `GET` request must therefore never change anything.

Checking a password keeps a process busy for a quarter of a second. Use [workers](#several-requests-at-once), so that others do not wait. Four workers checked about 15 passwords per second in a [measurement](../benchmarks/README.md#accounts). There is no confirmation by e-mail, no way to recover a forgotten password by itself, no second factor and no login through other sites. Nobody has reviewed the security of this library independently.

## Exact

A Decimal is binary, so 0.1 + 0.2 is not exactly 0.3. An `exact.Number` is. It has the Int fields `units` and `places`, and stands for the units divided by 10 to the power of places, so 12.50 has 1250 units and 2 places.

| Unit | Behavior | Example | Result |
| --- | --- | --- | --- |
| `Of(units, places)` | A number from its parts | `exact.Of(1250, 2)` | `{units: 1250, places: 2}` |
| `Parse(value)` | Reads forms such as `12` and `-0.50`, and keeps every place. Gives a `ResultNumber` | `exact.Parse("-0.50")` | `{ok: true, value: {units: -50, places: 2}, error: }` |
| `Show(value)` | Writes all places | `exact.Show(exact.Of(-5, 2))` | `-0.05` |
| `Add(a, b)` | Exact sum, with the larger number of places | `exact.Show(exact.Add(exact.Of(1, 1), exact.Of(20, 2)))` | `0.30` |
| `Subtract(a, b)` | Exact difference | `exact.Show(exact.Subtract(exact.Of(1, 0), exact.Of(1, 2)))` | `0.99` |
| `Multiply(a, b)` | Exact product, with the places of both added | `exact.Show(exact.Multiply(exact.Of(15, 1), exact.Of(25, 1)))` | `3.75` |
| `Divide(a, b, places)` | Quotient rounded to a number of places | `exact.Show(exact.Divide(exact.Of(2, 0), exact.Of(3, 0), 4))` | `0.6667` |
| `Round(value, places)` | Rounds to a number of places, or adds zeros | `exact.Show(exact.Round(exact.Of(125, 2), 1))` | `1.2` |
| `Compare(a, b)` | -1, 0 or 1 | `exact.Compare(exact.Of(10, 1), exact.Of(1, 0))` | `0` |
| `ToDecimal(value)` | Nearest binary Decimal | `exact.ToDecimal(exact.Of(125, 2))` | `1.25` |

`Round` and `Divide` send halves to the even digit, so 1.25 becomes 1.2 and 1.35 becomes 1.4. Places are zero or more. Units are 64-bit, which allows about 18 digits. A result outside that range, or division by zero, stops the program instead of giving a wrong number. Round after multiplying to keep the number of places small.

Numbers cannot use the operators `+` or `==`, since there is no exact number type in the language itself.

## Larger example

[examples/std/expenses.nave](../examples/std/expenses.nave) reads a JSON file and adds up exact amounts with `fs`, `io`, `json` and `exact`.
