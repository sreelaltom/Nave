# Nave

Nave is an experimental, context-oriented programming language. Its first compiler checks typed units and translates them to C for native execution. The compiler is written in Python using only the standard library.

## Try it

Requirements are Python 3.10+ and a C compiler supporting GCC/Clang-style flags for native builds.

```sh
python3 -m nave check examples/order.nave
python3 -m nave run examples/order.nave
python3 -m nave context examples/order.nave --unit OrderTotal
python3 -m nave context examples/order.nave --unit OrderTotal --json
python3 -m nave context examples/order.nave --unit OrderTotal --deps --source --json
python3 -m nave build examples/order.nave -o order
./order
python3 -m unittest discover -s tests -v
```

The example prints `63.5`. To invoke another unit with positional arguments in declaration order

```sh
python3 -m nave run examples/order.nave --entry Total 4.5 2
```

This prints `9`. Set `CC` to select a different C compiler. An optional editable install provides the `nave` command via `python3 -m pip install -e .`.

## Language v0.1

```nave
unit Total
    price: Decimal
    quantity: Int
    out Decimal

    => price * quantity
end

unit Order
    price: Decimal
    quantity: Int
    out Decimal

    let subtotal = Total(price, quantity)
    if quantity > 10
        => subtotal * 0.9
    else
        => subtotal
    end
end

unit Main
    out Decimal
    => Order(12.5, 4)
end
```

- A unit declares inputs, then one output type. Inputs are positional when calling a unit.
- `let` binds a local value. `=>` returns a value from the unit. Each path must return.
- `if` requires a Boolean condition and an `else` block. Each block closes with `end`.
- Types are `Int` (signed 64-bit on supported C targets), `Decimal` (binary double precision), and `Bool` (`true` or `false`).
- Expressions support parentheses, numeric `+`, `-`, `*`, unary signs, comparisons, `not` for Booleans, and unit calls. Integer values can be promoted to Decimal. Integer arithmetic wraps using the native compiler's `-fwrapv` behavior.
- Each statement occupies one line. Indentation is for readability. `#` starts a comment.

The spelling Decimal currently denotes a binary floating-point value. It is unsuitable for exact financial calculations. The name and numeric semantics remain open for revision.

## Context output

`context` checks the file and prints contracts and direct unit dependencies. JSON output includes input types, output type, dependencies and the unit's source line. This lets a tool select relevant source for an AI task. Use `--deps` to include transitive dependencies and `--source` to include the selected units’ source. Without these flags the summary stays compact.

## Current scope

This is a single-file prototype. It supports native executables on systems with a compatible C compiler. It does not yet implement modules across files, strings, collections, external capabilities, library bindings, web or mobile targets, or a package manager. Explicit capabilities and independent evaluation remain design work. No security or performance guarantees have been established.

## Token efficiency

The [benchmark](benchmarks/README.md) measures actual token counts for source layouts and context bundles with two tiktoken encodings. Results are in [token-results.json](benchmarks/token-results.json). It does not measure AI editing accuracy.

## Next milestones

1. Test syntax and context summaries on representative AI editing tasks and measure tokens and success rates.
2. Specify numeric semantics, richer types, modules, and precise diagnostics.
3. Design external operations and interoperability, with independent review of the resulting runtime.
4. Evaluate native performance and add web targets and application libraries incrementally.
