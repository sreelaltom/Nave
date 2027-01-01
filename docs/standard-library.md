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

`Join` currently concatenates repeatedly. Large inputs can incur quadratic copying and allocation. Searching, splitting, formatting and a bulk join runtime operation remain planned.

Run `python3 benchmarks/std_text.py` after `make` to measure a small context example and local join timings. Optional `tiktoken` provides token counts. The [recorded results](../benchmarks/std-text-results.json) include process startup time and do not establish general performance or AI comprehension.

## Math

Import `std/math.nave` by relative path. `MinInt`, `MaxInt`, `AbsInt` and `ClampInt` operate on integers. `ClampInt` expects `low <= high`. Integer negation wraps for the minimum signed integer, including in `AbsInt`. `MinDecimal` and `MaxDecimal` compare binary floating-point values and return the second argument when the comparison is false, including for NaN.

## Collections

Import `std/collections.nave` by relative path. `SumInt` adds a list using Nave's wrapping integer arithmetic. `ContainsInt` stops at the first match. `FirstInt` and `LastInt` return `std.core`'s `MaybeInt`, with `present` false for an empty list. The module imports `core.nave` automatically.

These initial APIs use concrete types. Generic collection operations and additional math functions remain planned.
