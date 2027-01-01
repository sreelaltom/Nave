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
