# Nave

Nave is an experimental, context-oriented programming language. The standalone compiler is written in C++17. It can emit Linux x86-64 executables directly for Int and Bool programs, with a C backend for other supported programs. Running the standalone compiler requires no Python.

## Build the compiler

On Linux or macOS, install a C++17 compiler and Make. The C backend requires a GCC/Clang-compatible C compiler. The direct backend needs no C compiler.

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

On Windows, a compatible C++ compiler can build the bootstrap directly with `c++ -std=c++17 -O2 src/main.cpp -o nave.exe`. Windows support has not yet been verified. Set `CC` to the C compiler executable path if the C backend is needed.

## Documentation

Read the [documentation index](docs/README.md) for the language reference, grammar, compiler guide and AI context workflow. Update these documents alongside language changes.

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

The compiler is a C++ bootstrap and is not self-hosted yet. The default backend tries direct Linux x86-64 code generation for Int and Bool programs, then falls back to C for unsupported programs or hosts. Use `--backend native` to require direct compilation. See the [compiler guide](docs/compiler.md). The prototype supports single-file programs and does not yet implement strings, collections, external capabilities, library bindings or web and mobile targets. Security and performance guarantees have not been established.

## Development roadmap

Checked items are implemented or measured in the current prototype. Unchecked items remain planned. Update this checklist in the same change that completes a feature, after its tests pass. Version numbers are milestones and may change.

### v0.1 — Language foundation

- [x] Define typed units with inputs, outputs and return expressions.
- [x] Add local values, conditionals and unit composition.
- [x] Add basic static type checking and line-based diagnostics.
- [x] Generate native executables through C.
- [x] Add check, run, build and context commands.
- [x] Add dependency summaries and optional source bundles for AI context.
- [x] Add initial compiler tests and token-count measurements.

### v0.2 — Standalone compiler

- [x] Build the standalone C++17 compiler.
- [x] Run the compiler without Python.
- [x] Emit Linux x86-64 ELF executables directly for Int and Bool programs.
- [x] Test native builds, execution, diagnostics and context output.
- [x] Keep the Python implementation as an optional reference.

### v0.3 — Types and collections

- [ ] Add Text literals, concatenation and text operations.
- [ ] Add records with typed fields and field access.
- [ ] Add lists with typed elements and indexing.
- [ ] Add iteration over collections.
- [ ] Specify numeric types and exact decimal behavior.
- [ ] Extend native code generation, context output and tests for new types.
- [ ] Benchmark AI editing accuracy and token use on representative tasks.

### v0.4 — Modules

- [ ] Support units and types across files.
- [ ] Add imports and explicit exports.
- [ ] Track dependencies across modules in context output.
- [ ] Add incremental checking and rebuilds.

### v0.5 — External operations and interoperability

- [ ] Specify external operations and explicit capabilities.
- [ ] Add runtime support for external operations and evaluate its behavior independently.
- [ ] Add bindings to existing libraries.
- [ ] Document the interoperability model.

### v0.6 — Backend applications

- [ ] Add a standard library for common application tasks.
- [ ] Add HTTP server and API support.
- [ ] Build and test a small backend example.
- [ ] Benchmark native execution time, memory use and compilation time.

### v0.7 — Web applications

- [ ] Add a browser target using JavaScript or WebAssembly as appropriate.
- [ ] Add browser library integration and a frontend example.
- [ ] Test shared code across browser and server targets.

### v0.8 — Desktop applications

- [ ] Add Windows, macOS and Linux build support and test each target.
- [ ] Integrate a desktop UI library.
- [ ] Build and package a sample desktop application.

### Later milestones

- [ ] Explore mobile targets and build a mobile example.
- [ ] Add a package manager and library distribution.
- [ ] Add a testing framework and documentation generator.
- [ ] Add editor support, including a VS Code extension.
- [ ] Add direct floating-point code generation.
- [ ] Add direct backends for other operating systems and architectures.
- [ ] Evaluate native optimizations and compare performance on representative workloads.
- [ ] Test AI comprehension, edit success and context cost against established languages.
- [ ] Rewrite the compiler in Nave when the language can express it.
- [ ] Publish a stable language specification and release v1.0.
