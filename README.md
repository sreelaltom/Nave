# Nave

Nave is an experimental, context-oriented programming language. The standalone compiler is written in C++17 and translates checked Nave units to C for native compilation. Running the standalone compiler requires no Python.

## Build the compiler

On Linux or macOS, install a C++17 compiler and Make. Native program builds also require a GCC/Clang-compatible C compiler.

```sh
make
./build/nave check examples/order.nave
./build/nave run examples/order.nave
```

The example prints `63.5`. To use the short command in your current terminal

```sh
export PATH="$PWD/build:$PATH"
nave check examples/order.nave
nave run examples/order.nave --entry Total 4.5 2
nave build examples/order.nave -o order
./order
```

On Windows, a compatible C++ compiler can build the bootstrap directly with `c++ -std=c++17 -O2 src/main.cpp -o nave.exe`. Windows support has not yet been verified. Set `CC` to the C compiler executable path if needed.

## Language v0.2

```nave
unit Total
    price: Decimal
    quantity: Int
    out Decimal

    => price * quantity
end

unit Main
    out Decimal
    => Total(19.5, 3)
end
```

- A unit declares inputs, then one output type. Calls use positional arguments.
- `let` binds a local value. `=>` returns a value. Every path must return.
- `if` requires a Boolean condition and an `else` block. Each block closes with `end`.
- Types are `Int` (signed 64-bit on supported targets), `Decimal` (binary double precision), and `Bool` (`true` or `false`).
- Expressions support parentheses, numeric `+`, `-`, `*`, unary signs, comparisons, `not` and unit calls. Integer values can be promoted to Decimal. Integer arithmetic wraps using the native compiler's `-fwrapv` behavior.
- Each statement occupies one line. Indentation is for readability. `#` starts a comment.

Decimal currently means binary floating point and is unsuitable for exact financial calculations. Numeric semantics remain open for revision.

## AI context

```sh
nave context examples/order.nave --unit OrderTotal --deps --source --json
```

The command checks the file and returns contracts and direct dependencies. `--deps` includes transitive dependencies and `--source` adds their source. Omit these flags for a smaller summary.

## Tests and benchmarks

```sh
make test
```

The earlier Python implementation remains as a reference for the token benchmark and its test suite. It is optional for normal compiler use. See the [benchmark guide](benchmarks/README.md) for its Python dependencies and measured results.

## Current scope

The compiler is a C++ bootstrap, written specifically for Nave. It is not self-hosted yet. Native executable generation uses the system C compiler. The prototype supports single-file programs and does not yet implement strings, collections, external capabilities, library bindings or web and mobile targets. Security and performance guarantees have not been established.

## Next milestones

1. Expand types and collections, then add modules across files.
2. Specify numeric semantics and improve diagnostics.
3. Design external operations and interoperability.
4. Evaluate native performance and add platform targets incrementally.
5. Consider self-hosting once Nave can express its own compiler.
