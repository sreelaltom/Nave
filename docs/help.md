# Help

## Installing

| Problem | Solution |
| --- | --- |
| `nave: command not found` | Run `export PATH="$PWD/build:$PATH"` in the repository, or `sudo make install`. Put the `export` line with the full path into `~/.bashrc` to keep it |
| `make` finds no `g++` | `sudo apt install g++ make` |
| `make` says that `objcopy`, `ld`, `nm` or `od` is missing | `sudo apt install binutils coreutils`, then `make clean` and `make`. Without them, most programs need the C backend |
| A program needs the C backend, but there is no C compiler | `sudo apt install gcc`, or set `CC` to another one |
| `cannot read module std/...` | The compiler did not find its library. Keep `build` inside the repository, or use `make install`, which copies both |
| `libsqlite3.so.0` or `libssl.so.3` is not installed | `sudo apt install libsqlite3-0 libssl3t64`, or `libssl3` on older systems |

## While writing a program

| Problem | Solution |
| --- | --- |
| Many mistakes at once | `nave check FILE --fix` writes the corrections that are certain. Then read the first message that is left |
| `uses console`, and a diff with a new line | The unit prints or calls a unit that does. Add the line, or run `--fix`. See [capabilities](language.md#capabilities) |
| `only one call in a statement may use a capability` | Put each result in a `let` of its own, so that their order is clear |
| `does not return on every path` | Add a `=>` at the end, or an `else` |
| `cannot compare` two lists or records | Compare their fields, or write a [test](language.md#tests), where `==` compares everything |
| An empty list needs its type | `List[Int]()`. As an argument or field, `[]` is enough |
| `7 / 2` is 3 | Two Ints give an Int. Write `7.0 / 2` for 3.5 |
| `0.1 + 0.2` is not exactly 0.3 | Decimal is binary, as in most languages. Use [Exact](standard-library.md#exact) for money |
| `expected unit or record Name` in the first line | The file is not a Nave file, or a statement stands outside a unit |

The [table of messages](language.md#error-messages) explains more.

## While a program runs

| Problem | Solution |
| --- | --- |
| See what a unit does | `do io.WriteError("x is " + toText(x))` needs `uses console` in the unit and its callers. A [test](language.md#tests) or `nave run FILE --entry Unit 5` needs neither |
| `nave:FILE:LINE: division by zero`, and similar | The program stopped at this line. Check the value first. Such a stop cannot be caught, so use [units that return a result](language.md#failures) for what can fail |
| `nave: stack overflow` | A unit calls itself too often. Use a loop, or make the call to itself the last thing that the unit does |
| `nave: allocation failed` | The program needs more memory than there is |
| `Address already in use` | Another program has the port, often an earlier start of the same server. Stop it or choose another port |
| `Permission denied` for a port below 1024 | See [HTTPS](standard-library.md#serve-https) |
| `database is locked` | Another program changed the database for more than 5 seconds. Keep transactions short, and use `PRAGMA journal_mode = WAL` |
| A server forgets a value between requests | Pass it to the next call of `Serve`. With workers, each has its own, so keep shared values in the database |

## From other languages

| In other languages | In Nave |
| --- | --- |
| `def area(w, h): return w * h` | `unit Area`, each input on a line `w: Int`, `out Int` and `=> w * h`, then `end` |
| `print(x)` | `do io.WriteLine(toText(x))` with `import "std/io.nave" as io` |
| `f"{name}: {n}"` | `name + ": " + toText(n)`, or `text.Format("{}: {}", [name, toText(n)])` |
| `x = 1`, then `x += 1` | `var x = 1`, then `set x = x + 1`. `let` for what never changes |
| `items.append(x)` | `set items = append(items, x)` |
| `items[i] = x` | Not available for lists. Make a new list in a loop, or use a `Map[Int, T]` and `set items = put(items, i, x)` |
| `len(x)` | `size(x)`, for texts, lists and maps |
| `for i in range(10)` | `for i in collections.RangeInt(0, 10)` |
| `break`, `continue` | A condition in `while`, or `=>` from a unit of its own |
| `{"tea": 5}`, `d.get("x", 0)` | `Map[Text, Int]("tea": 5)`, `get(d, "x", 0)` |
| `class`, `struct`, `interface` | `record` for the data, and units that take it. There are no methods and no inheritance |
| `user.age = 25` | `let older = User(user, age: 25)` makes a changed copy |
| `null`, `None` | `core.MaybeText` and others, with `present` and `value` |
| `try`/`except`, `throw`, `if err != nil` | `let x = try F() else ...` at a call, and `=> fail "reason"` in the unit that fails |
| `lambda`, functions as values | Not available. Write a loop or a unit |
| `async`, threads | Not available. A server uses [workers](standard-library.md#several-requests-at-once) |
| `import json` | `import "std/json.nave" as json`. `toJson(record)` writes JSON without it |
| `assert` | A line in a `test` |
| `pip install`, `npm install` | There is no package manager. Copy files into the project and import them |

## What Nave cannot do

- It makes Linux x86-64 programs. Other systems go through the C backend and are not tested.
- There are no windows, mobile or browser programs, and no way to start other programs, unless a C library does it through an [external unit](interoperability.md#calling-a-c-library).
- There are no threads, generic records, functions as values, or packages to download.
- SQLite, PostgreSQL, MySQL and MariaDB are the only databases in the library. There is none for NoSQL databases such as Redis and MongoDB.
- A program cannot choose its exit status or react to being stopped.
- There is no editor plugin, formatter or debugger.
- The syntax can still change between versions. Nave is a prototype by a small project, and has not been used for large systems.

The [roadmap](../README.md#development-roadmap) shows what is planned.

## Nothing here helps

Make the program as small as possible while the problem stays, and open an issue at [github.com/sreelaltom/Nave](https://github.com/sreelaltom/Nave/issues) with the program, the command, what it printed and `nave --version`.
