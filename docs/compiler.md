# Compiler guide

## Build

The compiler source uses C++17. On Linux or macOS, install a C++17 compiler and Make, then run `make` from the repository root. The binary is `build/nave`. A GCC/Clang-compatible C compiler is required when using the C backend.

```sh
make
./build/nave check examples/fibonacci.nave
./build/nave run examples/fibonacci.nave
make test
```

The example prints `55`. Add the repository's `build` directory to your shell's `PATH` to use `nave` from other directories.

## Commands

```sh
nave check FILE
nave run FILE [--entry NAME] [--backend auto|native|c] [VALUES...]
nave build FILE -o OUTPUT [--entry NAME] [--backend auto|native|c]
nave context FILE [--unit NAME] [--deps] [--source] [--json]
```

`check` parses and type-checks without building an executable. `run` builds a temporary executable and runs it. `build` writes an executable to the requested path. Both default to the `Main` unit. Entry arguments are positional.

## Backends

- `auto` tries the direct backend and falls back to generated C when the program is unsupported.
- `native` emits an ELF executable directly on Linux x86-64. It currently supports `Int` and `Bool` in units reachable from the entry. It does not invoke a C compiler.
- `c` generates C and invokes `cc`, or the compiler executable selected by `CC`. It supports the current numeric types on platforms with compatible compiler flags.

Use `--backend native` to require direct code generation and receive an error if a program or host is unsupported. The compiler itself still needs a C++ compiler when built from source.

```sh
nave run examples/fibonacci.nave --backend native
nave build examples/fibonacci.nave --backend native -o fib
./fib
```

## Implementation

`src/main.cpp` contains the line parser, expression parser, type checker, dependency tracking, C code generation and CLI. `src/native_x64.hpp` contains the direct Linux x86-64 emitter and its small output runtime. The optional Python reference lives in `nave/`.

The direct backend currently has no floating-point support. Other operating systems and architectures use the C backend when available. See the [roadmap](../README.md#development-roadmap) for planned work.
