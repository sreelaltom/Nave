# Standard library

The standard library has four modules, all written in Nave and found in the `std` directory.

- [Text](#text) searches, splits, trims, pads and formats text.
- [Math](#math) rounds, limits and combines numbers.
- [Collections](#collections) searches, slices, sorts and generates lists.
- [Core](#core) represents values that may be absent and results that may fail.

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

The examples in the tables use the import names `text`, `math`, `items` and `core`. The test suite runs every example and checks that every library unit has one.

There are no generic types yet, so units that work on lists or optional values exist once for `Int` and once for `Text`. Values created by library units live until the program exits.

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

To build long text, append pieces to a list and join them once, since each `+` copies the whole text. Case conversion, regular expressions and number parsing are not included.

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

`MinDecimal` and `MaxDecimal` return the second argument when either is NaN. `Sqrt` uses Newton's method, so the last digit may differ from a correctly rounded result. `ModInt` stops the program when the divisor is zero. Logarithms, trigonometry, fractional powers and random numbers are not included.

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
| `ResultInt`, `ResultText` | `ok: Bool`, `value`, `error: Text` |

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
