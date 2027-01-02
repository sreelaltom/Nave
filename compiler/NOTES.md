# Notes for work on the compiler in Nave

State: loading, names, parsing and checking are written. Corrections and code generation are not. The C++ compiler in `src/` stays the reference: the same lines with the same message texts.

## Files

| File | Work |
| --- | --- |
| `main.nave` | Entry. Prints `OK`, or `path:line: message` with the source line. |
| `syntax.nave` | Second entry, for the tests. Prints files, records, units, trees and mistakes in the form of `nave syntax FILE`. |
| `reading.nave` | Loads, resolves and parses a program. |
| `tokens.nave`, `files.nave`, `names.nave` | Lines into tokens; files and imports; names of types and calls. |
| `expressions.nave`, `statements.nave`, `declarations.nave` | Parsers. |
| `operations.nave` | The table of runtime operations, a copy of that in `src/operations.hpp`. |
| `types.nave` | Helpers for types, which are texts such as `List[Int]`. |
| `program.nave` | The contracts of all units and records (`Program`, `Contract`, `Known`), and readable names. |
| `hints.nave` | Hints that are part of a message. |
| `scope.nave` | Names in a unit, the context of an expression, and the result of checking one. |
| `conversions.nave`, `operators.nave`, `calls.nave`, `values.nave` | Expressions: implied conversions, operators, matching arguments, and everything else. |
| `generated.nave` | Units that the compiler writes itself: JSON writers, row readers. |
| `expand.nave` | Lines with `try`, and the lines of a test. |
| `blocks.nave` | Statements, returns on every path, unreachable lines. |
| `contracts.nave` | Declared types, records that contain themselves, type variables. |
| `checker.nave` | The queue of units, copies of generic units, questions about files. |

## Design

- The parser keeps what it read before a mistake. The tree then ends with a part of kind `wrong`, whose name is the message. The checker goes from left to right, so an earlier mistake in a type wins, as in C++, where parsing and checking are one step.
- Checking gives a typed tree. `type` is the type of an expression. Kinds that the checker adds: `decimal` (Int to Decimal), `convert`, `record`, `copy`, `row`, `rows`, `json`, `object`, `built`, `call`, `said`, `done`. A call has the name of the generic copy that it needs. `at` and `stop` are token places, for corrections.
- On failure, `value` still has the tree so far, with notes of kinds `reported`, `elsewhere`, `uses` and `question`. An empty error means that another line has the mistake (`give_up` in C++). `blocks.Noted` collects the notes.
- The first message of a line wins. Only "needs the line uses ..." replaces an earlier one of its kind (`State.asking`).
- The check itself reads no files. It collects questions, such as which library file has a unit. `checker.Answer` answers them, and the check runs again.
- Copies and generated units go into the queue in the order of C++ and have the same names (`__nave_m_with_...`, `__nave_m_json_...`, `__nave_m_row_...`), because some messages show them.

## Comparing

```sh
make
python3 tests/nave_parser.py      # NAVE_PARSER_DAMAGED, NAVE_PARSER_FIRST, SHOW
python3 tests/nave_checker.py -v  # NAVE_CHECKER_DAMAGED, NAVE_CHECKER_FIRST, SHOW
```

`nave_parser.py` takes every program in the repository. `nave_checker.py` takes `tests/nave_checker_cases.py` and the programs in `tests/*.sh`, and damages programs in names, types, arguments and operators. Both compare trees, lines and messages without exemptions. Last results, without differences: 268 programs and 9600 damaged (seeds 1-600 and 50000-58999); 671 programs and 10500 damaged (seeds 1-1500 and 100000-108999). 9000 take about a minute, and the normal run of `nave_checker.py` about 13 s.

Medians of 21 runs: `compiler/main.nave` 95 ms, C++ 80 ms; `examples/backend/main.nave` 19 ms, C++ 26 ms.

## Left, in this order

1. Compare `operations.nave` with `src/operations.hpp` in `tests/nave_parser.py`. The comment in `operations.nave` already says so, but that test does not exist.
2. Add `python3 tests/nave_checker.py` to `test` in the Makefile, after `nave_parser.py`, and run `make test`. It has not been run with these changes.
3. Update "The compiler in Nave" in `docs/compiler.md`: the table, both entries, both tests. It still says that types are not checked.
4. Tidy: the condition in unit `Problem` of `blocks.nave`, unused units and imports.
5. Corrections, then code generation.

## Known differences

- A file with invalid UTF-8 or a null byte is refused as a whole.
- Paths through symbolic links are not made canonical.
- Not compared: `set error = ...` after a line with `try ... else error`; a name such as `__nave_m1_Trim` written by hand, which C++ shows as `text.Trim`.
- A record that contains itself and is read from rows crashes the C++ compiler only (see below).

## Odd behaviour of the C++ checker

Numbers 1 to 6 are copied, so that the comparison holds. When one is changed in `src/`, change it here too. None has been changed.

1. A unit `keys` in the entry file breaks `toJson` of a map, because the generated writer calls it.
2. Some messages show the internal name of a generic copy, such as `__nave_m_with_Pick__p_Int does not return on every path`.
3. A test line `1 == 1 and (2 == 2)` is refused, because `and (` is taken for a call.
4. A unit `get`, `put`, `has`, `remove` or `keys` in the entry file replaces the built-in one in other files too.
5. A point without digits is a Decimal: `let x = .` passes `nave check`, and the C compiler then fails.
6. `else:` gets the general message and not `write only else`, because a colon makes it look like `name: Type`.
7. `List[M](rows)` with `record M(present: Bool, value: M)` never ends in `column_reader` and crashes.

`nave syntax` does not print `expected at least one unit`; the tests take it from `nave check`. Inputs of Main of a wrong type are only refused by `run` and `build`.

## Learned about Nave

- Units that call each other must share a file, since imports cannot form a cycle.
- `try` loses what was found before the failure, unless the unit gives the same result record. That is why failures carry a tree.
- There are no generic records, so each result needs its own. State is passed through every statement.
