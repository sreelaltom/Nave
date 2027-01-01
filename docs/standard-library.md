# Standard library

The standard library is a set of modules in the `std` directory. They are written in Nave on top of a small set of [runtime operations](interoperability.md#runtime-operations).

- [Text](#text) searches, splits, trims, pads and formats text.
- [Math](#math) rounds, limits and combines numbers.
- [Collections](#collections) searches, slices, sorts and generates lists.
- [Core](#core) represents values that may be absent and results that may fail.
- [Encoding](#encoding) converts between Text, bytes, hexadecimal and Base64.
- [IO](#io) reads standard input, writes to the console and works with open files.
- [FS](#fs) reads, writes and manages files and directories, and handles paths.
- [Time](#time) reads clocks and converts dates and durations.
- [JSON](#json) parses and writes JSON.
- [Exact](#exact) calculates with exact base-10 numbers, such as amounts of money.

Units marked with a capability, such as `files`, reach outside the program. A unit that calls them needs a matching `uses` line. See [Capabilities](language.md#capabilities).

Import a module by its path relative to your file. Named imports such as `"std.text"` are not available yet.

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

There are no generic types yet, so units that work on lists or optional values exist separately for types such as `Int` and `Text`. Values created by library units live until the program exits.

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
| `Atan(value)` | Angle with this tangent | `math.Atan(1)` | `0.78539816339744828` |
| `Atan2(y, x)` | Angle of the point (x, y), from -pi to pi | `math.Atan2(1, -1)` | `2.3561944901923448` |

`MinDecimal` and `MaxDecimal` return the second argument when either is NaN. `Sqrt` uses Newton's method, so the last digit may differ from a correctly rounded result. `ModInt` stops the program when the divisor is zero. The units from `PowReal` on call the C mathematics library, `libm.so.6`. Random numbers are not included.

## Collections

| Unit | Behavior | Example | Result |
| --- | --- | --- | --- |
| `RangeInt(start, stop)` | Integers from `start`, not including `stop` | `items.RangeInt(0, 4)` | `[0, 1, 2, 3]` |
| `SumInt(values)` | Sum, wrapping on overflow | `items.SumInt([4, -2, 7])` | `9` |
| `SortInt(values)` | Ascending order | `items.SortInt([3, 1, 2])` | `[1, 2, 3]` |
| `MinimumInt(values)` | Smallest value as a `MaybeInt` | `items.MinimumInt([3, 1])` | `{present: true, value: 1}` |
| `MaximumInt(values)` | Largest value as a `MaybeInt` | `items.MaximumInt([3, 1])` | `{present: true, value: 3}` |
| `ContainsInt(values, item)` | Whether the item occurs | `items.ContainsInt([1, 2], 2)` | `true` |
| `ContainsText(values, item)` | The same for Text | `items.ContainsText(["a"], "b")` | `false` |
| `IndexOfInt(values, item)` | Position of the first match, or -1 | `items.IndexOfInt([5, 6], 6)` | `1` |
| `IndexOfText(values, item)` | The same for Text | `items.IndexOfText(["a"], "b")` | `-1` |
| `CountInt(values, item)` | Number of matches | `items.CountInt([1, 2, 1], 1)` | `2` |
| `CountText(values, item)` | The same for Text | `items.CountText(["a", "a"], "a")` | `2` |
| `FirstInt(values)` | First element as a `MaybeInt` | `items.FirstInt([4, 5])` | `{present: true, value: 4}` |
| `FirstText(values)` | First element as a `MaybeText` | `items.FirstText(["a", "b"])` | `{present: true, value: a}` |
| `LastInt(values)` | Last element as a `MaybeInt` | `items.LastInt(List[Int]())` | `{present: false, value: 0}` |
| `LastText(values)` | Last element as a `MaybeText` | `items.LastText(["a", "b"])` | `{present: true, value: b}` |
| `ConcatInt(first, second)` | Joins two lists | `items.ConcatInt([1], [2, 3])` | `[1, 2, 3]` |
| `ConcatText(first, second)` | The same for Text | `items.ConcatText(["a"], ["b"])` | `[a, b]` |
| `ReverseInt(values)` | Reverse order | `items.ReverseInt([1, 2, 3])` | `[3, 2, 1]` |
| `ReverseText(values)` | The same for Text | `items.ReverseText(["a", "b"])` | `[b, a]` |
| `SliceInt(values, start, length)` | Part of a list. Positions outside it are ignored | `items.SliceInt([1, 2, 3, 4], 1, 2)` | `[2, 3]` |
| `SliceText(values, start, length)` | The same for Text | `items.SliceText(["a", "b"], 1, 9)` | `[b]` |
| `DistinctInt(values)` | Keeps the first of each value | `items.DistinctInt([2, 1, 2])` | `[2, 1]` |
| `DistinctText(values)` | The same for Text | `items.DistinctText(["a", "a"])` | `[a]` |

`Distinct` compares every pair, so it suits short lists. Sorting Text needs Text ordering, which the language does not define yet.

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

`Write` replaces a file in place, so a crash or a full disk can leave it incomplete. Write to another name and use `Remove` and `Rename` when that matters. `Read` loads the whole file. Use [IO](#io) to read a large file line by line, and note that each line's Text is kept until the program exits.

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

`Parse` gives a `ResultDocument`, whose `value` is a `Document`. A Document holds `nodes`, a list of `Node` records in the order they appear, starting with the root at position 0. A Node has these fields.

| Field | Meaning |
| --- | --- |
| `kind: Text` | `object`, `array`, `text`, `number`, `bool` or `null` |
| `key: Text` | Its name in the object around it, otherwise empty |
| `value: Text` | The text, the number as written, `true`, `false` or `null`. Empty for objects and arrays |
| `parent: Int` | Position of the object or array around it, or -1 |

In the examples, `document` is the parsed value of `{"a": {"b": [1, 2.5, true, "x"]}}`.

| Unit | Behavior | Example | Result |
| --- | --- | --- | --- |
| `Parse(source)` | Reads one JSON value. Errors give the character position, counted from 1 | `json.Parse("[1, ]")` | `{ok: false, value: {nodes: []}, error: unexpected ] at character 5}` |
| `TextAt(document, path)` | The text at a path of names and array indexes | `json.TextAt(document, "a.b.3")` | `{ok: true, value: x, error: }` |
| `IntAt(document, path)` | A number without a fraction or exponent | `json.IntAt(document, "a.b.0")` | `{ok: true, value: 1, error: }` |
| `DecimalAt(document, path)` | A number as a binary Decimal | `json.DecimalAt(document, "a.b.1")` | `{ok: true, value: 2.5, error: }` |
| `BoolAt(document, path)` | true or false | `json.BoolAt(document, "a.c")` | `{ok: false, value: false, error: a.c is missing}` |
| `Find(document, path)` | Position of the value at a path | `json.Find(document, "a.b")` | `{present: true, value: 2}` |
| `Member(document, position, name)` | Position of a named value in an object. The last one counts when a name repeats | `json.Member(document, 0, "z")` | `{present: false, value: 0}` |
| `Children(document, position)` | Positions of the values directly in an object or array | `json.Children(document, 2)` | `[3, 4, 5, 6]` |
| `Write(document, position)` | JSON for a value, without spaces | `json.Write(document, 2)` | `[1,2.5,true,"x"]` |
| `Quote(value)` | JSON for a Text | `json.Quote("a\tb")` | `"a\tb"` |
| `Object(fields)` | JSON for an object. Each `Field` has a name and a value that is already JSON | `json.Object([json.Field("n", "1")])` | `{"n":1}` |
| `Array(values)` | JSON for an array of values that are already JSON | `json.Array(["1", json.Quote("a")])` | `[1,"a"]` |

Names that contain a dot cannot be used in a path, so use `Member` for them. Each lookup searches the document, so visit long arrays with `Children`. Keep amounts of money as JSON texts, or read the number as written from the node's `value` and pass it to `exact.Parse`. A null character, written `\u0000`, is an error because Text cannot hold it.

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
        set names = append(names, json.Write(document, name.value))
    end
    let count = json.IntAt(document, "items.1.count")
    => json.Object([json.Field("names", json.Array(names)), json.Field("last", toText(count.value))])
end
```

```output
{"names":["Tea","Jam"],"last":3}
```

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
