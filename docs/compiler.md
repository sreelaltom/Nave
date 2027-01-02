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
nave check FILE [--fix]
nave edit FILE [--fix] [--test]
nave test FILE [NAME...] [--all] [--backend auto|native|c]
nave run FILE [--entry NAME] [--backend auto|native|c] [--allow LIST] [VALUES...]
nave build FILE -o OUTPUT [--entry NAME] [--backend auto|native|c] [--allow LIST]
nave context FILE [--unit NAME] [--deps] [--source] [--json | --compact]
nave context FILE NAME... [--source | --lines] [--also FILE] [--json]
```

`check` parses and type-checks without building an executable. It shows every line with a mistake, up to 20, and the corrected line where it can find one. `run` and `build` print the same. `--fix` writes the corrections into the files. See [error messages](language.md#error-messages). `edit` [changes declarations by name](ai-context.md#edits-by-name) and then checks the same way, and with `--test` also runs the tests. `test` runs the [tests](language.md#tests) that a change since the last time can affect. `run` builds an executable, runs it and [keeps it for the next time](#stored-programs). `build` writes an executable to the requested path. Both default to the `Main` unit. Entry arguments are positional. Int, Decimal, Bool and Text inputs can be passed on the command line. Record and list inputs must be constructed inside Nave. Results may include records and lists.

Int and Decimal arguments may have leading whitespace and a sign. Trailing characters and out-of-range values are rejected. Bool arguments must be exactly `true` or `false`. Both backends report `wrong number of arguments`, `invalid number` or `expected Bool` on standard error and exit with status 2.

`--allow LIST` stops `run` and `build` when the entry unit uses a capability that is not in the comma-separated list, such as `--allow console,files`. Without the option, every capability is allowed. See the [limits of capabilities](interoperability.md#limits-of-capabilities).

### Options

| Option | Commands | Effect |
| --- | --- | --- |
| `--entry NAME` | run, build | Starts at this unit instead of `Main` |
| `--backend NAME` | run, build, test | `auto`, `native` or `c`, see [backends](#backends) |
| `--allow LIST` | run, build | Refuses a program that uses other capabilities |
| `-o FILE`, `--output FILE` | build | Where to write the program |
| `--incremental` | check, build | Does nothing when nothing changed, see [incremental builds](#modules-and-incremental-builds) |
| `--fix` | check, edit | Writes the corrections into the files |
| `--test` | edit | Also runs the tests |
| `--all` | test | Also runs tests that passed before and did not change |
| `--unit NAME`, `--deps`, `--source`, `--json`, `--compact` | context | Select and shape the [contracts](ai-context.md) |
| `--edit`, `--lines`, `--also FILE` | context | Shape the [edit context](ai-context.md#edit-context). `--edit` is the longer form of giving names |
| `--version`, `--help` | none | Print the version or the commands |

`FILE` is the file that holds `Main`. What follows it in `nave run` and is not an option above goes to the program. `nave syntax FILE` only serves the [comparison of the compilers](#the-compiler-in-nave).

### Exit status

| Status | Meaning |
| --- | --- |
| 0 | The command worked. For `run` and built programs, `Main` returned, also when the text it returned describes a failure |
| 1 | The program has mistakes, a test failed, there are no tests, or the program stopped, for example with a division by zero or because its output could not be written |
| 2 | The arguments of the program do not fit the inputs of `Main` |

`run` gives the status of the program. On Linux it becomes the program, so stopping `nave run` stops the program too. A program cannot choose its status. `check`, `build` and `test` write mistakes to standard error.

### Environment variables

| Variable | Effect |
| --- | --- |
| `CC` | The C compiler for the C backend, first `cc` |
| `NAVE_CACHE` | Where `run` and `test` keep what they know. Empty for nowhere, see [stored programs](#stored-programs) |
| `XDG_CACHE_HOME`, `HOME` | Decide that place when `NAVE_CACHE` is not set |
| `SSL_CERT_FILE` | Read by running programs: the authorities to trust for `https://` and databases |
| `NAVE_GC_STRESS` | Read by running programs, to test the [collector](#memory) |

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

`src/main.cpp` contains the frontend, type checker, dependency tracking, C code generation and CLI. `src/corrections.hpp` finds the [corrections](#corrections) for mistakes, `src/edit.hpp` makes the changes of `nave edit`, `src/tests.hpp` runs tests, `src/modules.hpp` loads imports, and `src/syntax.hpp` prints trees for the [compiler in Nave](#the-compiler-in-nave). `src/c_runtime.hpp` contains the C runtime and type emitter. `src/native_x64.hpp` writes x86-64 instructions and ELF files, `src/native_units.hpp` generates the code of units, and `src/native_runtime.hpp` contains runtime routines. `src/operations.hpp` contains the [runtime operations](interoperability.md#runtime-operations) for files, the console and clocks. `src/network.hpp` adds sockets, TLS through OpenSSL, HTTP message framing and worker processes, `src/crypto.hpp` adds hashes and random values, `src/database.hpp` adds SQLite, and `src/build_operations.sh` prepares all of them for the direct backend. This step needs `cc`, `ld`, `nm`, `objcopy` and `od` on Linux x86-64. Without them the compiler still builds, and programs that use texts, records, lists or runtime operations need the C backend. `src/heap.hpp` allocates and frees values for both backends and contains shared text, list and map routines. Maps are hash tables whose start value differs in each run, so that input cannot be chosen to make them slow.

Direct executables report exhausted stack space as `nave: stack overflow` on standard error and exit with status 1. A signal handler installed at startup detects the fault, so calls carry no extra check. The available depth depends on the operating system's stack limit and the size of each call frame. A unit that directly returns a call to itself does not consume stack on either backend. The C backend does not provide the diagnostic, and the depth of its other recursion depends on the C compiler's optimizations.

The optional Python reference in `nave/` covers the original v0.1 subset and does not implement v0.3. Other operating systems and architectures currently require the C backend. Direct executables do not require a C compiler, though the compiler itself is built with C++17.

## The compiler in Nave

Nave is being moved to a compiler that is written in Nave, one part at a time. The C++ compiler stays the one to use until the new one passes every test. Two parts are done. The first loads a program with its imports and parses it. The second finds what each name stands for and checks types, capabilities and results on every path.

| Files in `compiler/` | Work |
| --- | --- |
| `main.nave` | Checks a program and prints `OK` or its mistakes. |
| `syntax.nave` | Prints how a program was read, for the tests. |
| `reading.nave`, `files.nave`, `names.nave` | Load the files and their imports, and give types and calls the names that the whole program uses. |
| `tokens.nave`, `expressions.nave`, `statements.nave`, `declarations.nave` | Split lines into names, numbers, texts and signs, and parse them into trees. |
| `checker.nave`, `blocks.nave`, `contracts.nave` | Check the units in order, their statements, and the types that they declare. |
| `values.nave`, `calls.nave`, `operators.nave`, `conversions.nave`, `scope.nave` | Find the names and types in an expression. |
| `program.nave`, `types.nave`, `operations.nave`, `generated.nave`, `expand.nave`, `hints.nave` | Contracts of all units, helpers for types, the runtime operations, units that the compiler writes itself, lines with `try`, and hints in messages. |

```sh
build/nave run compiler/main.nave --allow files examples/order.nave std
```

A mistake is shown as `path:line: message` with the source line. There are no corrections yet, and no executable is made. Both are the next parts.

Two tests compare it with the C++ compiler. Lines and messages must be the same.

- `tests/nave_parser.py` compares the trees of every program in the repository and of 600 copies with random damage, and the table of [runtime operations](interoperability.md#runtime-operations). Set `NAVE_PARSER_DAMAGED` and `NAVE_PARSER_FIRST` to try more programs or others. It uses `nave syntax FILE`, which exists only for this.
- `tests/nave_checker.py` compares the mistakes in 671 programs, most of them with one mistake each, and in 1,500 copies with random damage to names, types, arguments and operators. `NAVE_CHECKER_DAMAGED` and `NAVE_CHECKER_FIRST` work in the same way.

Files that are not valid UTF-8 are refused as a whole by the new compiler, and paths through symbolic links are not resolved. [compiler/NOTES.md](../compiler/NOTES.md) has the design, the known differences and what is left. See also the [measurements](../benchmarks/README.md#the-compiler-in-nave).

## Corrections

Most places that find a mistake also propose new text for the line, such as `swapped(line, from, to)` in `src/main.cpp`. `src/corrections.hpp` then puts all proposals in place at once, in memory, and checks the whole program again. When a corrected line has another mistake, its proposal is added, and a line without one loses its correction when nothing else changes. Mistakes that only appear now, such as a caller that needs a new `uses` line, join the list. A statement that the check had to skip, because it uses a value with a mistake, keeps no correction either. A proposal that guesses, such as a similar name, is dropped when its unit gets a new mistake without a correction. This repeats until nothing changes, at most 40 times. A program without mistakes is checked once as before.

`tests/test_corrections.py` damages programs at random, puts the printed corrections into them and checks them again.

## Generic units

A unit whose inputs mention a type such as `T` is a pattern and is not compiled itself. Checking a call finds the types from its arguments and adds a copy of the unit for them, which is then checked and compiled like any other unit. Calls with the same types share a copy. A call that would need ever larger types is an error. Mistakes in a copy are reported once in the unit's own line, or at the call when the unit belongs to the standard library.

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

The same directory holds `tests`, the fingerprints of tests that passed. A fingerprint covers the compiler, the test, and every unit and record that it depends on, without comments. It is a check against changes and not against manipulation.

## Optimizations

The direct backend generates the code of each unit from expression trees, in `src/native_units.hpp`. There is no option to choose a level, as all programs get the same code.

- Constant integer and Boolean expressions are folded, with wrapping arithmetic, and branches with a constant condition are removed after both sides were type checked. Unused scalar bindings with pure expressions are removed too.
- Inputs, locals and parts of expressions are kept in registers, those used most in loops first. Arguments and results are passed in registers.
- Small units without loops are inlined, and a unit that directly returns a call to itself becomes a loop.
- `for` over `RangeInt` counts without making a list. The address and size of a list, and fields that stay the same, are read once before the loop.
- Division by a constant uses multiplication or shifts. Choices between two whole numbers that take a few instructions are made without a jump. A `while` checks its condition at the end of each round.
- Memory is allocated, and elements are appended, without a call in the usual case.
- Each unit starts on a 64-byte boundary, which makes timings less sensitive to the size of the code before it.

Both backends share these:

- `set m = put(m, key, value)`, and the same with `remove` and `append`, changes the map or list in place when no other name, field or element can refer to it. The compiler proves this for local variables. In every other case the original stays unchanged, so programs cannot observe the difference.
- Texts joined with several `+`, and `toJson`, are written into one new text at once.
- Sorting, integer ranges, searching and cutting texts, and reading numbers and JSON are [runtime operations](interoperability.md#runtime-operations).
- Programs with more than 2 MB of values ask Linux for large memory pages.

See the [measurements](../benchmarks/README.md#speed-of-common-tasks). `tests/test_random_programs.py` and `tests/test_random_loops.py` compare random programs with Python, and `tests/test_fast_paths.py` compares the JSON reader, sorting and text operations with slower implementations. Set `NAVE_RANDOM_PROGRAMS` and `NAVE_RANDOM_FIRST` to try more programs or others.

## Working on Nave

`make test` runs all tests, which takes some minutes. They need Python 3, and some also `openssl` and the libraries of SQLite and OpenSSL. When a PostgreSQL or MariaDB server is installed, the tests also start one of their own in a temporary directory. `sh tests/NAME.sh` and `python3 -m unittest tests.NAME` run one file.

| To change | Look at |
| --- | --- |
| Syntax or types | `src/main.cpp`, the parser in `compiler/`, [grammar.md](grammar.md) and [language.md](language.md) |
| A library unit | `std/`, its row in [standard-library.md](standard-library.md) and its contract in [ai-guide.md](ai-guide.md) or [ai-libraries.md](ai-libraries.md) |
| A runtime operation | The table in `src/operations.hpp` and [interoperability.md](interoperability.md#runtime-operations) |
| Generated code | `src/native_units.hpp` and `src/native_x64.hpp`, and the C generator in `src/main.cpp`. Both must give the same results |

Write tests for both backends. [Contribute to Nave](../CONTRIBUTING.md) explains how to send a change. [AGENTS.md](../AGENTS.md) describes how changes are branched, tested and merged, and the [roadmap](../README.md#development-roadmap) what is planned.
