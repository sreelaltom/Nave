# Standard libraries

## Core

The first library lives in `std/core.nave`. Import it using a path relative to your file. See [the example](../examples/std/core.nave).

```nave
import "../../std/core.nave" as core

unit Main
    out Int
    let value = core.SomeInt(42)
    => core.OrInt(value, 0)
end
```

The relative path depends on the location of your program. Named standard-library imports are not implemented yet.

| Types | Fields |
| --- | --- |
| `MaybeInt`, `MaybeText` | `present: Bool`, `value` |
| `ResultInt`, `ResultText` | `ok: Bool`, `value`, `error: Text` |

`SomeInt` and `SomeText` create present values. `NoneInt` and `NoneText` create absent values. `OrInt` and `OrText` return the supplied fallback when absent.

`OkInt` and `OkText` create successful results. `ErrInt` and `ErrText` take an error message. Inspect `ok` before using `value`. Fields contain zero or empty defaults when they do not apply. Records are public and can also be constructed directly, so callers can construct inconsistent values.

These are concrete types. Generic optional and result types, automatic propagation and a standard import resolver remain future work.

## Text

Import `std/text.nave` using a relative path. See [the text example](../examples/std/text.nave).

| Unit | Behavior |
| --- | --- |
| `IsEmpty(text)` | Returns whether the text is empty. |
| `Surround(text, before, after)` | Concatenates the three values in that order. |
| `Join(values, separator)` | Joins a `List[Text]`, inserting the separator between elements. An empty list produces empty text. |
| `JoinLines(values)` | Joins elements with a newline. |
| `Split(text, separator)`, `Lines(text)`, `Characters(text)` | Split on a separator, on newlines or into code points. |
| `IndexOf(text, part)` | Returns the code point position of the first match, or -1. |
| `Contains`, `StartsWith`, `EndsWith` | Test for a part, prefix or suffix. An empty part always matches. |
| `Count(text, part)` | Counts non-overlapping matches. An empty part gives 0. |
| `Slice(text, start, length)` | Returns code points from `start`, ignoring positions outside the text. |
| `Replace(text, old, new)` | Replaces every match. An empty `old` leaves the text unchanged. |
| `Trim`, `TrimStart`, `TrimEnd` | Remove spaces, tabs, newlines and carriage returns. |
| `Repeat(text, count)` | Repeats the text. A count below 1 gives empty text. |
| `PadLeft(text, width, fill)`, `PadRight` | Pad to a width in code points. Longer text is unchanged. |
| `Format(template, values)` | Replaces each `{}` with the next value. Missing values leave `{}` and extra values are ignored. |
| `FormatDecimal(value, places)` | Writes a fixed number of decimal places. |

`Join` uses the `joinText` runtime operation to measure the result and allocate it once. To build long text, append pieces to a list and join them once, since each `+` copies the whole text. Case conversion, regular expressions and number parsing are not included.

Run `python3 benchmarks/std_text.py` after `make` to measure a small context example and local join timings. Optional `tiktoken` provides token counts. The [recorded results](../benchmarks/std-text-results.json) include process startup time and do not establish general performance or AI comprehension.

## Math

Import `std/math.nave` by relative path. `MinInt`, `MaxInt`, `AbsInt` and `ClampInt` operate on integers. `ClampInt` expects `low <= high`. Integer negation wraps for the minimum signed integer, including in `AbsInt`. `MinDecimal` and `MaxDecimal` compare binary floating-point values and return the second argument when the comparison is false, including for NaN.

| Unit | Behavior |
| --- | --- |
| `SignInt`, `IsEven`, `IsOdd` | Return -1, 0 or 1, and test parity. |
| `ModInt(value, divisor)` | Remainder with the divisor's sign, unlike `%`. |
| `GcdInt(a, b)`, `LcmInt(a, b)` | Greatest common divisor and least common multiple. |
| `PowInt(base, exponent)` | Wraps on overflow. A negative exponent gives 0. |
| `AbsDecimal`, `ClampDecimal` | Decimal versions of the Int helpers. |
| `Floor`, `Ceil`, `Truncate`, `Round` | Return a whole Decimal. `Round` moves halves away from zero. |
| `PowDecimal(base, exponent)` | Takes an Int exponent, which may be negative. |
| `Sqrt(value)` | Uses Newton's method. The last digit may differ from a correctly rounded result. Negative input gives NaN. |

Division by zero in `ModInt` stops the program. Logarithms, trigonometry, fractional powers and random numbers are not included.

## Collections

Import `std/collections.nave` by relative path. `SumInt` adds a list using Nave's wrapping integer arithmetic. `ContainsInt` stops at the first match. `FirstInt` and `LastInt` return `std.core`'s `MaybeInt`, with `present` false for an empty list. The module imports `core.nave` automatically.

These units exist for both element types, with an `Int` or `Text` suffix: `Contains`, `First`, `Last`, `IndexOf`, `Count`, `Concat`, `Reverse`, `Slice` and `Distinct`. `IndexOf` returns -1 when the item is absent. `Slice(values, start, length)` ignores positions outside the list. `Distinct` keeps the first occurrence and compares every pair, so it suits short lists.

For integers, `MinimumInt` and `MaximumInt` return a `MaybeInt`, `SortInt` sorts in ascending order and `RangeInt(start, stop)` lists the integers before `stop`. Use `for i in items.RangeInt(0, 10)` for a counted loop. Sorting text needs Text ordering, which the language does not define yet.

These initial APIs use concrete types. Generic collection operations remain planned.

## What is written in Nave

All library units above are written in Nave. They rely on operators and these built-in operations, which both backends implement: `size`, `joinText`, `splitText`, `append`, `toText` and `toInt`. Values created by them live until the program exits.
