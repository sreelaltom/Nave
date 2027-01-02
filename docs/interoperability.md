# Interoperability

Nave programs reach the system and other libraries through external units. This page defines how they work, which operations the runtime provides, and where the guarantees of the language end.

## Model

There are three layers.

1. **Ordinary units** are written in Nave and checked completely.
2. **Runtime operations** are about ninety small functions that come with the compiler. They cover files, the console, sockets, HTTP message framing, SQLite databases, clocks, and work on texts, lists and JSON that must be fast. The standard library is built on them, and the compiler checks the types and the capability of each one.
3. **Other libraries** are shared C libraries such as `libm.so.6`. The author of the external unit describes the function, and the compiler trusts the description.

Each external unit states a capability, and every unit that calls it must state it too. `nave context` shows the capabilities of a unit in its contract. See [Capabilities](language.md#capabilities).

## Calling a C library

```nave
unit Variable
    name: Text
    uses native
    out Text
    from "libc.so.6" call text getenv
end
```

The body is one line: `from`, the file name of the library, `call`, a result kind and the name of the function. The library is found by the system loader at run time. A path is not accepted.

| Result kind | C type | `out` |
| --- | --- | --- |
| `int` | `int` | `Int`, or `Bool` where 0 is false |
| `unsigned` | `unsigned int` | `Int` |
| `long` | `int64_t` | `Int` |
| `double` | `double` | `Decimal` |
| `text` | `const char *` | `Text` |
| `void` | none | `Bool`, always true |

Inputs are passed in order.

| Input | C type |
| --- | --- |
| `Int` | `int64_t`, which also suits smaller integers and `size_t` |
| `Decimal` | `double` |
| `Bool` | `int` with 0 or 1 |
| `Text` | `const char *`, UTF-8 and ending in a null byte |

There can be at most 8 Decimal inputs and 6 others. A returned text is copied and checked, so the library keeps ownership of it. A null pointer stops the program with `external unit returned no text`, and invalid UTF-8 also stops it.

Write a small Nave unit around each external unit, to turn the library's error values into a `ResultInt` or `ResultText`. Keep the external unit private and export the other one. [examples/interop/zlib.nave](../examples/interop/zlib.nave) calls zlib, and [std/math.nave](../std/math.nave) binds nine functions of the C mathematics library.

```sh
nave run examples/interop/zlib.nave README.md
```

### What the author must ensure

The compiler cannot see C declarations, so a wrong description can crash the program or give a wrong result. Make sure that

- the result kind and input types match the C function
- the function does not keep or change a Text it receives. Nave may free the Text once the call is over
- `uses nothing` is true, meaning that the result depends only on the inputs and nothing else changes
- the function does not take callbacks, structures, `float`, output pointers or a variable number of arguments, none of which are supported.

To use such a function, write a small C library around it with the types above.

## Limits of capabilities

Capabilities make effects visible and keep them from being added by accident. `--allow` checks the declaration of the entry unit before anything runs.

They are not a sandbox. An external unit can call any function and declare `uses nothing`, so a program from someone you do not trust can still do anything that your account can. Search a program for `from "` to find every place where it leaves Nave. Use the operating system's own isolation for untrusted programs.

## Runtime operations

An external unit with the library name `"nave"` calls a runtime operation, as in `from "nave" call read_file`. Programs normally use the standard library instead.

| Operation | Inputs | Result | Capability | Used by |
| --- | --- | --- | --- | --- |
| `last_error` | none | Text | nothing | fs, io, net, http, sqlite |
| `write_console` | Int, Text | Bool | console | io |
| `read_line` | none | Text | console | io |
| `read_input` | none | Text | console | io |
| `read_file` | Text | Text | files | fs |
| `read_file_hex` | Text | Text | files | fs |
| `write_file` | Text, Text, Bool | Int | files | fs |
| `write_file_hex` | Text, Text | Int | files | fs |
| `replace_file` | Text, Text | Bool | files | fs |
| `file_kind` | Text | Int | files | fs |
| `file_size` | Text | Int | files | fs |
| `list_directory` | Text | Text | files | fs |
| `make_directory` | Text | Bool | files | fs |
| `remove_path` | Text | Bool | files | fs |
| `rename_path` | Text, Text | Bool | files | fs |
| `copy_file` | Text, Text | Bool | files | fs |
| `open_stream` | Text, Int | Int | files | io |
| `stream_line` | Int | Text | files | io |
| `stream_write` | Int, Text | Bool | files | io |
| `stream_close` | Int | Bool | files | io |
| `unix_milliseconds` | none | Int | clock | time |
| `steady_nanoseconds` | none | Int | clock | time |
| `sleep_milliseconds` | Int | Bool | clock | time |
| `net_listen` | Text, Int | Int | network | net, http |
| `net_port` | Int | Int | network | net, http |
| `net_accept` | Int, Int | Int | network | net |
| `net_connect` | Text, Int, Int | Int | network | net, http |
| `net_peer` | Int | Text | network | net |
| `net_receive` | Int, Int, Int | Text | network | net |
| `net_receive_hex` | Int, Int, Int | Text | network | net |
| `net_take` | Int, Int, Int | Text | network | postgres, mysql |
| `net_take_zero` | Int, Int | Text | network | postgres, mysql |
| `net_take_int` | Int, Int, Int | Int | network | postgres, mysql |
| `net_receive_line` | Int, Int, Int | Text | network | net |
| `net_send` | Int, Text, Int | Bool | network | net, http |
| `net_send_hex` | Int, Text, Int | Bool | network | net |
| `net_close` | Int | Bool | network | net, http |
| `net_secure` | Int, Text, Int | Bool | network | net, http |
| `http_secure` | Int, Text, Text | Bool | network | http |
| `http_workers` | Int, Int | Bool | network | http |
| `http_next` | Int, Int | Int | network | http |
| `http_respond` | Int, Text, Text | Bool | network | http |
| `http_receive` | Int, Bool, Int, Int | Bool | network | http |
| `http_head` | Int | Text | network | http |
| `http_body` | Int | Text | network | http |
| `crypto_random` | Int | Text | clock | crypto |
| `crypto_hash` | Text, Text | Text | nothing | crypto |
| `crypto_hmac` | Text, Text, Text | Text | nothing | crypto |
| `crypto_stretch` | Text, Text, Int | Text | nothing | crypto |
| `crypto_scrypt` | Text, Text, Int, Int | Text | nothing | crypto |
| `crypto_same` | Text, Text | Bool | nothing | crypto |
| `db_open` | Text, Int | Int | files | sqlite |
| `db_close` | Int | Bool | files | sqlite |
| `db_script` | Int, Text | Bool | files | sqlite |
| `db_start` | Int, Text | Int | files | sqlite |
| `db_bind_text` | Int, Int, Text | Bool | files | sqlite |
| `db_bind_hex` | Int, Int, Text | Bool | files | sqlite |
| `db_bind_int` | Int, Int, Int | Bool | files | sqlite |
| `db_bind_decimal` | Int, Int, Decimal | Bool | files | sqlite |
| `db_bind_null` | Int, Int | Bool | files | sqlite |
| `db_step` | Int | Int | files | sqlite |
| `db_columns` | Int | Int | files | sqlite |
| `db_name` | Int, Int | Text | files | sqlite |
| `db_kind` | Int, Int | Int | files | sqlite |
| `db_text` | Int, Int | Text | files | sqlite |
| `db_hex` | Int, Int | Text | files | sqlite |
| `db_int` | Int, Int | Int | files | sqlite |
| `db_decimal` | Int, Int | Decimal | files | sqlite |
| `db_end` | Int | Int | files | sqlite |
| `db_last_id` | Int | Int | files | sqlite |
| `range_int` | Int, Int | List[Int] | nothing | collections |
| `sort_int` | List[Int] | List[Int] | nothing | collections |
| `sort_text` | List[Text] | List[Text] | nothing | collections |
| `join_int` | List[Int], Text | Text | nothing | `joinText` of numbers |
| `index_of` | Text, Text | Int | nothing | text |
| `contains` | Text, Text | Bool | nothing | text |
| `starts_with` | Text, Text | Bool | nothing | text |
| `ends_with` | Text, Text | Bool | nothing | text |
| `slice_text` | Text, Int, Int | Text | nothing | text |
| `trim_text` | Text, Int | Text | nothing | text |
| `is_short_int` | Text | Bool | nothing | text |
| `read_int` | Text | Int | nothing | text |
| `json_decimal` | Decimal | Text | nothing | `toJson` |
| `json_nodes` | Text | List[Node] | nothing | json |
| `json_places` | List[Node] | List[Int] | nothing | json |
| `text_hex` | Text | Text | nothing | crypto, postgres, mysql |
| `int_hex` | Int, Int | Text | nothing | postgres, mysql |
| `byte_size` | Text | Int | nothing | http |
| `code_point` | Text | Int | nothing | encoding, json |
| `from_code_point` | Int | Text | nothing | encoding, json |
| `is_decimal` | Text | Bool | nothing | json, text |
| `is_json_plain` | Text | Bool | nothing | json, http |
| `quote_json` | Text | Text | nothing | json, `toJson` |
| `stop` | Text | Bool | nothing | reading rows as records |
| `parse_decimal` | Text | Decimal | nothing | text |
| `exact_add` | Int, Int | Int | nothing | exact |
| `exact_multiply` | Int, Int | Int | nothing | exact |
| `exact_divide` | Int, Int, Int | Int | nothing | exact |

Operations that fail give `""`, `false`, `0` or `-1`. The reason is available from `last_error` until the next operation, so read it in the following statement. `stop` ends the program with a message. The `exact_` operations stop the program instead when the result does not fit an Int. `write_file` takes the path, the text and whether to add to the end. `exact_divide(a, b, places)` gives `a * 10^places / b` with halves rounded to even. `open_stream` takes 0 to read, 1 to replace and 2 to add.

Connections and listeners are numbers that are never used twice, with 0 for a failure. The last input of the receiving, sending, accepting and connecting operations is a time limit in milliseconds, and the one before it in the receiving operations is a size limit in bytes. `net_take` and `net_take_int` wait for exactly the stated number of bytes, where a negative number means that the lowest byte comes first. `net_take` leaves the bytes in place when they are not valid text. `int_hex` takes the number of bytes in the same way. `net_take_zero` waits for a text that ends with a null byte. `http_next(listener, limit)` waits for a complete request on any connection of a listener. `http_receive(connection, headless, limit, timeout)` waits for a response, where `headless` says that the request was `HEAD`. Afterwards `http_head` gives the first line and then a line `name:value` for each header, and `http_body` the decoded body. `http_respond` takes the status line and headers, each ending with a line break, and adds the length and connection headers.

The `crypto_` operations call the OpenSSL library, except for random bytes, which come from the system, and `crypto_same`. Bytes and salts are hexadecimal digits with small letters. `crypto_hash` and `crypto_hmac` take the name of the algorithm first. `crypto_scrypt` takes the power of two for its steps, and the number of repetitions.

The `db_` operations call the SQLite library, which is loaded when a program opens its first database. They have the capability `files`, because that is what SQLite reads and writes. `db_open` takes the path and the time to wait for a lock in milliseconds. `db_start(database, sql)` begins a statement and gives the number of values it needs. The `db_bind_` operations set a value by its place, counted from 1. `db_step` gives 1 for a row, 0 at the end and -1 for an error, and the operations after it read a column, counted from 0. `db_end` finishes the statement and gives the number of rows changed. Each database has one running statement at most, and keeps the last 16 prepared.

### What is written in Nave

Everything else in `std` is Nave. For HTTP, the operations find where a message begins and ends, and the library does the rest: requests, responses, headers, status codes, queries, URLs and checks of outgoing headers. Nave code also includes the JSON units, Base64, hexadecimal and UTF-8 bytes, dates and their text forms, paths, exact arithmetic apart from the three operations above, and all of `std.text`, `std.math` and `std.collections` except the operations above and the functions from `libm.so.6`. `json_nodes` reads correct JSON. For a text with a mistake it gives an empty list, and Nave code reads the text again to say what is wrong and where. File and stream units in Nave add error messages and result records.

### Where the operations live

`src/operations.hpp`, `src/network.hpp` and `src/database.hpp` hold one C source for both backends, so they behave the same. The C backend includes it in the program it generates, with the network and database parts only when they are used. For the direct backend, `src/build_operations.sh` compiles it to position-independent machine code when the compiler is built, and the code is copied into programs that need it. Together with the memory management in `src/heap.hpp`, it takes about 44 KB in each program that uses texts, records or lists. The network part adds about 16 KB and the database part about 10 KB to programs that use them.

## Platform support

External units need Linux. On the direct backend they need x86-64 and glibc, version 2.34 or later for programs with texts, records, lists or runtime operations. Other libraries must be installed on the computer that runs the program. With the C backend they are also needed when it is built, and the compiler in use must accept `-l:NAME`. Other operating systems have not been tested.

## Verification

`tests/test_capabilities.py` checks the rules, files, streams, the console and the clock. `tests/test_network.py` checks sockets, the HTTP library and the example backend with split, pipelined, malformed and randomly damaged messages, slow clients and clients that leave. `tests/test_sqlite.py` compares the SQLite library with Python's `sqlite3` module, and covers locks, a full database and a process that is killed while it writes. `tests/test_libraries.py` compares the encoding, URL, JSON, time, exact, number and mathematics units with Python's implementations on random inputs. All of them run every program on both backends. The [benchmark guide](../benchmarks/README.md#libraries-with-effects) records the results and their limits.
