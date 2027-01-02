# Nave

Nave is an experimental, context-oriented programming language. The standalone compiler is written in C++17. It emits Linux x86-64 executables directly for all current language features. The C backend remains available for other supported hosts and comparison. Running the standalone compiler requires no Python.

## Build the compiler

On Linux or macOS, install a C++17 compiler and Make. The C backend requires a GCC/Clang-compatible C compiler. The direct backend needs no C compiler. Text, collections and Decimal I/O on Linux x86-64 use the glibc runtime.

```sh
make
./build/nave check examples/order.nave
./build/nave run examples/order.nave
```

The example prints `63.5`. Run `make install` to install the compiler with its library, or use the short command in your current terminal

```sh
export PATH="$PWD/build:$PATH"
nave check examples/order.nave
nave run examples/order.nave --entry Total 4.5 2
nave build examples/order.nave -o order
./order
```

On Windows, a compatible C++ compiler can build the bootstrap directly with `c++ -std=c++17 -O2 src/main.cpp -o nave.exe`. Windows support has not yet been verified. Set `CC` to the C compiler executable path if the C backend is needed.

## Documentation

- [Getting started](docs/getting-started.md) builds a first program step by step.
- [Language reference](docs/language.md) describes every feature with examples.
- [Standard library](docs/standard-library.md) lists every library unit with an example.
- [Interoperability](docs/interoperability.md) explains how programs reach files, the console, the network and C libraries.
- [Build a backend](docs/backend.md) makes a server with users and a database, and puts it on the internet.
- [Help](docs/help.md) answers common questions and compares Nave with other languages.
- [Documentation index](docs/README.md) also covers the grammar, compiler and AI guides.

The test suite runs the examples in the first three documents. Update these documents alongside language changes.

## Language v0.3

```nave
record User
    name: Text
    age: Int
end

unit Greet
    user: User
    out Text
    => "Hello, " + user.name
end

unit Main
    out Text
    let user = User("Alex", 24)
    => Greet(user)
end
```

Nave supports Int, Decimal, Bool, Text, typed lists and maps, records, unit calls, conditionals and iteration. Use `var` and `set` for mutable local values, and copy a record with changes as in `User(user, age: 25)`. `try` takes the value of a call that can fail, or returns the failure. See the [language reference](docs/language.md) for syntax and semantics.

Decimal uses binary floating point and is unsuitable for exact financial calculations. Use [std.exact](docs/standard-library.md#exact) for exact base-10 numbers such as amounts of money.

## Modules

Import exported units and records from another file.

```sh
nave run examples/modules/main.nave --backend native
nave check examples/modules/main.nave --incremental
nave build examples/modules/main.nave -o app --incremental
```

See the [module reference](docs/language.md#modules) for syntax and the [compiler guide](docs/compiler.md) for cache behavior.

## Files, input and C libraries

A unit that reaches outside the program lists its capabilities, and so does every unit that calls it.

```nave
import "std/fs.nave" as fs

unit Main
    path: Text
    uses files
    out Text
    let file = fs.Read(path)
    if file.ok
        => toText(size(file.value)) + " characters"
    end
    => file.error
end
```

```sh
nave run examples/std/expenses.nave examples/std/expenses.json
nave run examples/interop/zlib.nave README.md
```

External units call functions in C libraries. Capabilities make effects visible but are not a sandbox. See [Interoperability](docs/interoperability.md).

## HTTP servers

A server waits for a request, answers it and repeats with its new state.

```nave
import "std/http.nave" as http

unit Serve
    server: http.Server
    visits: Int
    uses network
    out Text
    let request = http.Next(server)
    if not request.ok
        => request.error
    end
    do http.Respond(request.value, http.Reply(200, "Visit " + toText(visits)))
    => Serve(server, visits + 1)
end

unit Main
    uses network
    out Text
    let server = http.Listen("127.0.0.1", 8080)
    if not server.ok
        => server.error
    end
    => Serve(server.value, 1)
end
```

The [example backend](examples/backend) is a JSON API that keeps tasks in an [SQLite](docs/standard-library.md#sqlite) database and answers with four [worker processes](docs/standard-library.md#several-requests-at-once). Programs can request `https://` addresses and [serve HTTPS](docs/standard-library.md#serve-https) themselves, without another server in front. See the [HTTP library](docs/standard-library.md#http) for what it checks and its limits. Programs can also use [PostgreSQL](docs/standard-library.md#postgres), [MySQL and MariaDB](docs/standard-library.md#mysql) servers. The [accounts library](docs/standard-library.md#accounts) adds users, passwords and logins, as in the [accounts example](examples/accounts).

## AI context

```sh
nave context examples/modules/main.nave --unit Main --deps --source --compact
```

To change units, records or fields, ask for their edit context. It contains the source, the contracts they use and the lines that use them. Lines that are alike in several files appear once. It works while the program has errors.

```sh
nave context examples/modules/main.nave pricing.Total Item.price
```

`nave edit` changes units by name, in whatever file they are, and then checks the program.

```sh
nave edit main.nave <<'E'
unit Total
-    => item.price * count
+    => item.price * count + 5
E
```

Models that do not know Nave can start from the compact [AI guide](docs/ai-guide.md), and add the [library page](docs/ai-libraries.md) for files, input, HTTP, SQLite, PostgreSQL, MySQL, time, JSON and exact numbers.

Without `--edit`, the command checks the file and returns contracts and direct dependencies. `--deps` includes transitive unit and record dependencies and `--source` adds their source. Omit these flags for a smaller summary.

## Tests and benchmarks

```sh
make test
```

The earlier Python implementation remains as a reference for the token benchmark and its test suite. It is optional for normal compiler use. See the [benchmark guide](benchmarks/README.md) for its Python dependencies and measured results.

## Current scope

The compiler is a C++ bootstrap and is not self-hosted yet. A [compiler in Nave](docs/compiler.md#the-compiler-in-nave) has its first two parts, the parser and the type checker. The direct Linux x86-64 backend supports all current language features, including Text, records, lists, mutable locals and loops. It uses glibc for allocation, text operations and formatted output. Memory of values that are no longer used is freed while the program runs. Use `--backend native` to require direct compilation. See the [compiler guide](docs/compiler.md). Platform integrations and performance guarantees remain unestablished. The [v0.4 benchmark](benchmarks/v04-results.json) shows compact context savings on a synthetic project. In a [comparison of thirteen small tasks](benchmarks/README.md#speed-of-common-tasks) on one machine, Nave took a fourteenth to a fiftieth of Python's time on calls, loops, numbers, lists, records and sorting, and a quarter to a sixth on texts, maps and JSON. Recursive calls, matrices and very short loops take 2 to 3 times as long as in C. The same tasks and three more in [C++, Go, Rust and Java](benchmarks/README.md#other-languages) give a similar picture. Over fourteen tasks Nave took 666 ms, compared with 767 for C++, 955 for C, 962 for Rust, 1,277 for Java and 9,975 for Python. It builds fastest, but needs more memory with much data, 388 MB in all compared with 251 for C and 713 for Python. Go and Rust programs are about a quarter shorter.

## Development roadmap

Checked items are implemented or measured in the current prototype. Everything that is still open is listed in simple steps under [Still to do](#still-to-do). Update this checklist in the same change that completes a feature, after its tests pass. Version numbers are milestones and may change.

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

- [x] Add Text literals, concatenation, equality and size.
- [x] Add records with typed fields and field access.
- [x] Add typed lists, indexing and bounds diagnostics.
- [x] Add iteration and mutable local bindings.
- [x] Specify integer and binary Decimal behavior and conversions.
- [x] Add direct Decimal compilation on Linux x86-64.
- [x] Extend C code generation, context output, documentation and tests for new types.
- [x] Add token measurements and an AI editing task evaluation harness.
- [x] Measure AI editing accuracy with actual model-generated candidates, in a [first small comparison](benchmarks/README.md#nave-and-python-editing-comparison).
- [x] Add exact base-10 decimal arithmetic, as `std.exact` with 64-bit units.

### v0.3.1 — Direct native runtime

- [x] Generate Text operations and record values directly.
- [x] Generate lists, indexing, loops and mutable locals directly.
- [x] Add an allocation arena with cleanup at normal program exit. It has since been replaced by freeing values during the run.
- [x] Run supported Linux x86-64 programs without a C compiler.
- [x] Compare direct output with the C backend and test runtime diagnostics.
- [x] Report stack overflow in direct executables with a diagnostic.
- [x] Match entry argument parsing and diagnostics between the direct and C backends.

### v0.4 — Modules

- [x] Support units and types across files.
- [x] Add imports and explicit exports.
- [x] Track dependencies across modules in context output.
- [x] Add opt-in graph-level incremental checking and rebuild caching.
- [x] Measure module context size and record initial build and runtime benchmarks.

### v0.5 — External operations and interoperability

The proposed library names below describe the intended Nave ecosystem. Names and APIs may change during implementation. Start with the core libraries in v0.5 and expand application libraries in later milestones.

#### Standard libraries and runtime

- [x] `std.core` — optional values for `Int` and `Text`, and results for `Int`, `Text`, `Decimal` and `Bool`. Generic records remain planned.
- [x] `std.text` — joining, searching, splitting, slicing, trimming, replacing, padding, formatting and number parsing.
- [x] `std.math` — min, max, clamp, absolute value, rounding, powers, divisors, roots, logarithms and trigonometry.
- [x] `std.collections` — searching, slicing, reversing, concatenating and removing duplicates for lists of every type, sorting by keys, plus integer ranges, sums and extremes.
- [x] Add the operations these libraries need: division, remainder, list append, text splitting and number conversion.
- [x] Add `and` and `or`, `else if` chains and optional `else`.
- [x] Add edit context: one unit's source with the contracts it uses and its callers.
- [x] Support records and programs with errors in edit context, and report errors in several units at once.
- [x] Add named arguments for units and records, copying a record with changes and an error for swapped names.
- [x] Add a compact language guide for AI models and measure its size.
- [x] Document every language feature, built-in operation and library unit with examples that the test suite runs.
- [x] `std.time` — timestamps, UTC dates, durations and elapsed time. Time zones remain planned.
- [x] `std.io` — line streams and console input and output.
- [x] `std.fs` — paths, directories and file operations.
- [x] `std.encoding` — byte, UTF-8 and Base64 conversions.
- [x] `std.json` — JSON parsing and serialization.
- [x] Define the runtime operations needed by these libraries and document which parts are written in Nave.

#### Application libraries

- [x] `std.net`, `std.url` and `std.http` — TCP connections, URLs, and an HTTP server and client.
- [x] `std.sqlite` — SQLite databases through the existing library.
- [x] `std.crypto` and `std.accounts` — hashes, signatures, passwords and random values, and users with logins.
- [x] `std.postgres` — PostgreSQL servers, written in Nave and tested with PostgreSQL 18.
- [x] `std.mysql` — MySQL and MariaDB servers, written in Nave and tested with MariaDB 11.8.

#### Interoperability work

- [x] Specify external operations and explicit capabilities.
- [x] Add runtime support for external operations and test it on its own.
- [x] Add bindings to existing libraries: the C mathematics library in `std.math` and zlib as an example.
- [x] Document the interoperability model.

#### Memory

- [x] Free values that are no longer used while a program runs, on both backends.
- [x] Speed up JSON parsing and writing, and measure memory use before and after.

### v0.6 — Backend applications

- [x] Add a standard library for common backend tasks: HTTP, URLs, JSON, SQLite, files, time and exact numbers.
- [x] Add HTTP server and API support.
- [x] Build and test a small [backend example](examples/backend).
- [x] Benchmark native execution time, memory use and compilation time.
- [x] Compare how AI models change the backend example in Nave and in Python, in a [small trial](benchmarks/README.md#backend-editing-trial).
- [x] Add `try` to return or answer failures in one line, database transactions with `Begin` and `Finish`, and JSON lists.
- [x] List the exact contract of every library unit in the AI guides, checked by a test, and compare and sort texts.
- [x] Let calls name only their last arguments.
- [x] Write records as JSON, read rows as records, pass plain values to SQL statements, and return `=> value` or `=> fail "message"`.
- [x] Compare how AI models change a program of 119 files in Nave and in Python, in a [second trial](benchmarks/README.md#large-project-trial).
- [x] Show a program's units by file in a short overview, and select a unit by its name alone.
- [x] Load long JSON lists in linear time.
- [x] Reuse the compiled program when `nave run` is repeated without changes.
- [x] Show several units, records and fields in one edit context, with uses that are alike shown once.
- [x] Report every wrong line in one check, with hints for what other languages write differently.
- [x] Let records hold lists of their own type, for trees.
- [x] Find the standard library from any folder, and install the compiler with `make install`.
- [x] Write Decimals with the fewest digits that read back as the same number.
- [x] Compare random programs on both backends with Python in the test suite.
- [x] Add typed maps with Int or Text keys, and compare their speed with Python.
- [x] Request `https://` addresses, with certificates checked by OpenSSL.
- [x] Serve HTTPS, with a certificate and key from PEM files.
- [x] Answer several requests at once with worker processes, and replace workers that fail.
- [x] Add user accounts with hashed passwords, logins that end and a limit for wrong passwords.
- [x] Add a tested guide from an empty folder to a public server, a help page, and checks that options, libraries and examples are documented.

### Other finished work

- [x] Write tests beside units and run only those that a change can affect, with `nave test`.
- [x] Show each mistake as a small diff with a correction that passed a check, and write the corrections with `check --fix`.
- [x] Keep values in registers, inline small units and change unshared lists and maps in place, and compare thirteen common tasks with C and Python.
- [x] Repeat with `while`.
- [x] Report a failure when a program cannot write its output, such as on a full disk.
- [x] Change units and records by name with `nave edit`, as whole declarations or single lines.
- [x] Write one unit for every type, as in `Contains(values: List[T], item: T)`.
- [x] Compare the run time, build time, memory and source size of sixteen tasks with [C++, Go, Rust and Java](benchmarks/README.md#other-languages).

### Still to do

These are all the open steps, in the order in which they help most. Each is small enough to finish, test and check off on its own.

#### 1. Nave builds itself

- [x] Write the parser in Nave.
- [x] Write the name lookup in Nave, which finds the unit, record or value that a name means.
- [x] Write the type checker in Nave.
- [ ] Write the error messages and corrections in Nave.
- [ ] Write the code generator for numbers and conditions in Nave.
- [ ] Write the code generator for text, lists, maps and records in Nave.
- [ ] Let the Nave compiler write a finished program file.
- [ ] Build the compiler with itself and get the identical file twice.
- [ ] Pass every test with the Nave compiler.

#### 2. No C inside programs

- [ ] Write the memory handling in Nave.
- [ ] Write the text operations in Nave.
- [ ] Write the list and map operations in Nave.
- [ ] Write the JSON and number operations in Nave.
- [ ] Write the file, console and time operations in Nave.
- [ ] Write the network and HTTP operations in Nave.
- [ ] Run a program without the C library.

#### 3. Proof that Nave suits AI models

- [ ] Count the tokens of the language comparison with a real tokenizer.
- [ ] Give models harder tasks in Nave and in Python, and compare.
- [ ] Repeat this with a larger project.
- [ ] Repeat this with models of other companies.
- [ ] Compare with Go, Rust and JavaScript too.
- [ ] Let a few people who do not know Nave try it, and fix what stops them.
- [ ] Let somebody outside the project repeat the measurements.

#### 4. Databases

- [ ] Test the MySQL library with a real MySQL server.
- [ ] Add Redis.
- [ ] Add MongoDB.
- [ ] Use every SQL database through the same units, so that changing the address is enough to switch.
- [ ] Let the accounts library work with PostgreSQL and MySQL.
- [ ] Change tables step by step when a program is updated.

#### 5. Servers

- [ ] Send and receive files and other bytes over HTTP.
- [ ] Finish the open requests when a server is stopped.
- [ ] Add WebSockets, for pages that update by themselves.
- [ ] Let a program choose its exit status.
- [ ] Start other programs.
- [ ] Add time zones.
- [ ] Measure complete servers on several machines, next to other languages.
- [ ] Have the security of the server reviewed by somebody else.

#### 6. Language

- [ ] Add generic records, such as one `Result[T]` for every type.
- [ ] Pass units as values.
- [ ] Run several pieces of work at once in one program.
- [ ] Leave a loop early.

#### 7. Tools

- [ ] Add a formatter.
- [ ] Color Nave programs in VS Code.
- [ ] Show errors in VS Code while typing.
- [ ] Add a debugger.
- [ ] Make documentation from the comments of a program.
- [ ] Add a package manager.
- [ ] Add a place to publish and find packages.

#### 8. Other systems

- [ ] Let GitHub build and test Nave on Linux after each push, and later on macOS and Windows.
- [ ] Offer finished builds for download, so that trying Nave needs no C++ compiler.
- [ ] Test Nave on Linux with ARM processors.
- [ ] Test Nave on macOS.
- [ ] Test Nave on Windows.
- [ ] Write programs for these systems directly, without a C compiler.

#### 9. Web pages, v0.7

- [ ] Run a small Nave program in a browser.
- [ ] Change a page and react to clicks from Nave.
- [ ] Build an example page with a Nave server.
- [ ] Test code that the page and the server share.

#### 10. Desktop and mobile, v0.8

- [ ] Open a window from Nave.
- [ ] Add buttons, text fields and lists.
- [ ] Build and package a sample desktop application.
- [ ] Build a sample mobile application.

#### 11. Version 1.0

- [ ] Write down the final rules of the language.
- [ ] Promise that later versions keep programs working.
- [ ] Release v1.0.

## Contribute

Nave needs people who try it, question it and improve it. [Contribute to Nave](CONTRIBUTING.md) lists ways to help, first tasks and how to send a change.

## License

[MIT](LICENSE)
