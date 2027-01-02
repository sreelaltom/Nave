# Compiler guide

## Build

The compiler source uses C++17. On Linux or macOS, install a C++17 compiler and Make, then run `make` from the repository root. The binary is `build/nave`.

```sh
make
./build/nave check examples/collections.nave
./build/nave run examples/collections.nave
make test
```

The example prints `Hello, Alex!`. Add the repository's `build` directory to your shell's `PATH` to use `nave` from other directories, or run `make install`. It copies the compiler to `PREFIX/bin` and the library to `PREFIX/lib/nave/std`, where `PREFIX` is `/usr/local` unless you set it. `make uninstall` removes both.

An import that starts with `std/` is looked up beside the importing file first. If there is no such file, the compiler uses its own library, which it finds in `std` in its directory, in `../std` or in `../lib/nave/std`.

## Commands

```sh
nave --version
nave check FILE
nave run FILE [--entry NAME] [--backend auto|native|c] [--allow LIST] [VALUES...]
nave build FILE -o OUTPUT [--entry NAME] [--backend auto|native|c] [--allow LIST]
nave context FILE [--unit NAME] [--deps] [--source] [--json | --compact]
nave context FILE NAME... [--source | --lines] [--also FILE] [--json]
```

`check` parses and type-checks without building an executable. It reports every line with a mistake, up to 20, and `run` and `build` print the same messages. See [error messages](language.md#error-messages). `run` builds an executable, runs it and [keeps it for the next time](#stored-programs). `build` writes an executable to the requested path. Both default to the `Main` unit. Entry arguments are positional. Int, Decimal, Bool and Text inputs can be passed on the command line. Record and list inputs must be constructed inside Nave. Results may include records and lists.

Int and Decimal arguments may have leading whitespace and a sign. Trailing characters and out-of-range values are rejected. Bool arguments must be exactly `true` or `false`. Both backends report `wrong number of arguments`, `invalid number` or `expected Bool` on standard error and exit with status 2.

`--allow LIST` stops `run` and `build` when the entry unit uses a capability that is not in the comma-separated list, such as `--allow console,files`. Without the option, every capability is allowed. See the [limits of capabilities](interoperability.md#limits-of-capabilities).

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

`src/main.cpp` contains the frontend, type checker, dependency tracking, C code generation and CLI. `src/c_runtime.hpp` contains the C runtime and type emitter. `src/native_x64.hpp` contains the direct x86-64 emitter, with runtime routines in `src/native_runtime.hpp`. `src/operations.hpp` contains the [runtime operations](interoperability.md#runtime-operations) for files, the console and clocks. `src/network.hpp` adds sockets and HTTP message framing, `src/database.hpp` adds SQLite, and `src/build_operations.sh` prepares all three for the direct backend. This step needs `cc`, `ld`, `nm`, `objcopy` and `od` on Linux x86-64. Without them the compiler still builds, and programs that use texts, records, lists or runtime operations need the C backend. `src/heap.hpp` allocates and frees values for both backends and contains shared text, list and map routines. Maps are hash tables whose start value differs in each run, so that input cannot be chosen to make them slow.

Direct executables report exhausted stack space as `nave: stack overflow` on standard error and exit with status 1. A signal handler installed at startup detects the fault, so calls carry no extra check. The available depth depends on the operating system's stack limit and the size of each call frame. A unit that directly returns a call to itself does not consume stack on either backend. The C backend does not provide the diagnostic, and the depth of its other recursion depends on the C compiler's optimizations.

The optional Python reference in `nave/` covers the original v0.1 subset and does not implement v0.3. Other operating systems and architectures currently require the C backend. Direct executables do not require a C compiler, though the compiler itself is built with C++17.

## Memory

Both backends use the same collector. When a program has allocated enough since the last time, at least 4 MB or as much as it still used then, the collector searches the stack for anything that could be the address of a value, follows the values it finds and makes the rest available again. The program waits meanwhile. In one test this took at most 0.3 ms with little in use, and 4 to 10 ms with a million records in use.

- A number on the stack or in a record can look like an address. This only keeps a value longer than necessary.
- Memory is reused by the program but not returned to the operating system before it ends.
- Programs reserve up to 256 GB of addresses at the start, without using that much memory. Tools may show it as virtual memory. Under a limit on address space, such as `ulimit -v`, the program reserves less and can use between a quarter and a half of the limit.
- On Windows, and when generated C is compiled with `-DN_PLAIN`, values stay until the program ends.

C compilers may keep only an address calculated from that of a list, which the collector would not recognize. Generated code prevents this at every list access with an instruction for GCC and Clang. Keep it in mind when changing the code generator or `src/heap.hpp`.

Set `NAVE_GC_STRESS=N` to collect at every Nth opportunity and overwrite freed memory. A value that is freed too early then shows up as a crash or wrong text. `tests/test_memory.py` runs random programs this way and compares them with a Python model. Run `python3 tests/test_memory.py 1000 2000` to try other random programs.

## Modules and incremental builds

Use the entry file as the command argument. The compiler loads its imports recursively and checks the complete graph.

```sh
nave run examples/modules/main.nave --backend native
nave check examples/modules/main.nave --incremental
nave build examples/modules/main.nave -o app --incremental
./app
```

Incremental checking and building are opt-in. A sidecar `.nave-cache` file records a fingerprint of the compiler, options and loaded source graph. Build cache hits also verify the output contents. The compiler still reads and parses the graph on each invocation. Any source change invalidates the whole graph, and a changed graph is checked and rebuilt in full. Remove the sidecar to force a rebuild, including after changing an external C toolchain.

## Stored programs

With the direct backend, `nave run` keeps the executable. When the same command runs again and nothing changed, the program starts without being compiled. The arguments of the program can differ.

Each stored program contains the full text of all its source files and where each import led, including library files that were first looked for beside the program. They are compared with the current files before every use, so dates do not matter. The compiler itself, the entry unit, `--backend`, `--allow` and the current directory must be the same too. Programs with errors are not stored.

The programs are in `~/.cache/nave`, or in `nave` inside `XDG_CACHE_HOME`. Set `NAVE_CACHE` to the absolute path of another directory, or to an empty text to store nothing. The directory must belong to the user and not be writable by others. Otherwise, or when it cannot be written, `run` compiles every time. Only the 50 programs used last are kept, and the directory can be deleted at any time. The C backend, Windows and `build` do not use it.

## Native integer optimizations

The Linux x86-64 backend folds constant integer and Boolean expressions and removes branches with a constant condition. Both branches are type checked before native emission. Integer folding follows the language's wrapping arithmetic. Decimal expressions, function calls and runtime operations are left intact.

The backend also removes unused scalar local bindings with pure expressions, inlines small scalar return expressions, and converts direct self-tail calls into jumps. It reuses registers for selected scalar expressions and uses shifts for multiplication by powers of two. Each unit starts on a 64-byte boundary, which makes timings less sensitive to the size of preceding code and adds up to 63 bytes of padding per unit. General register allocation and broader loop optimization remain planned.

Recursive Fibonacci mostly exercises calls and dynamic values, so it should not be used to measure the benefit of constant folding.
