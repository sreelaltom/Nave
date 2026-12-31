# Compiler guide

## Build

The compiler source uses C++17. On Linux or macOS, install a C++17 compiler and Make, then run `make` from the repository root. The binary is `build/nave`.

```sh
make
./build/nave check examples/collections.nave
./build/nave run examples/collections.nave
make test
```

The example prints `Hello, Alex!`. Add the repository's `build` directory to your shell's `PATH` to use `nave` from other directories.

## Commands

```sh
nave check FILE
nave run FILE [--entry NAME] [--backend auto|native|c] [VALUES...]
nave build FILE -o OUTPUT [--entry NAME] [--backend auto|native|c]
nave context FILE [--unit NAME] [--deps] [--source] [--json]
```

`check` parses and type-checks without building an executable. `run` builds a temporary executable and runs it. `build` writes an executable to the requested path. Both default to the `Main` unit. Entry arguments are positional. Int, Decimal, Bool and Text inputs can be passed on the command line. Record and list inputs must be constructed inside Nave. Results may include records and lists.

## Backends

- `auto` tries the direct backend and falls back to generated C when unsupported.
- `native` emits ELF executables directly on Linux x86-64 for all current language features. Programs using Text, records, lists or Decimal I/O require the glibc x86-64 loader and runtime.
- `c` generates C and invokes `cc`, or the compiler executable selected by `CC`. This backend requires GCC/Clang-compatible flags.

Use `--backend native` to require direct code generation and receive an error if the program or host is unsupported. The compiler itself still needs a C++ compiler when built from source.

```sh
nave run examples/fibonacci.nave --backend native
nave build examples/order.nave --backend native -o order
./order
```

## Implementation

`src/main.cpp` contains the frontend, type checker, dependency tracking, C code generation and CLI. `src/c_runtime.hpp` contains the C runtime and type emitter. `src/native_x64.hpp` contains the direct x86-64 emitter, with runtime routines in `src/native_runtime.hpp`. Both backends keep dynamically allocated values until program exit. The direct backend uses a linked allocation arena backed by glibc malloc and free. It releases the arena on normal exit.

The optional Python reference in `nave/` covers the original v0.1 subset and does not implement v0.3. Other operating systems and architectures currently require the C backend. Direct executables do not require a C compiler, though the compiler itself is built with C++17.
