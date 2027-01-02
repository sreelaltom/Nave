# Nave for AI models

Nave is statically typed. A program is a set of units (functions) and records. One statement per line, blocks close with `end`, `#` starts a comment.

```nave
import "../std/text.nave" as text

record Item
    name: Text
    price: Decimal
end

# Inputs first, then out, then the body. => returns.
export unit Describe
    items: List[Item]
    limit: Int
    out Text
    var total = 0.0
    var names = List[Text]()
    for item in items
        if size(names) >= limit
            => "too many"
        else if item.price > 0 and not (item.name == "")
            set total = total + item.price
            set names = append(names, item.name)
        end
    end
    => text.Join(names, ", ") + ": " + toText(total, 2)
end

unit Main
    out Text
    => Describe([Item("Tea", 2.5), Item("Jam", 4)], 10)
end
```

## Rules

- Types: `Int` (64-bit, wraps), `Decimal` (binary float), `Bool` (`true`, `false`), `Text`, `List[T]`, `Map[Int, T]`, `Map[Text, T]`, records. No null, own generics, lambdas, methods or classes.
- `let` is immutable. `var` is changed with `set`. Types are inferred. A name cannot be declared again while it is in scope, including as a loop variable. Separate blocks and loop passes can reuse names.
- Declarations can be in any order.
- Arguments can be named, in any order: `Item(price: 4, name: "Jam")`. Unnamed ones come first: `Item("Jam", price: 4)`. Name them when neighbours share a type. Swapped names such as `Size(height, width)` are an error.
- A record can have a list or map of its own type as a field, for trees.
- Maps are values too: `var m = Map[Text, Int]("a": 1)`, then `set m = put(m, "b", 2)`. Keys keep the order they were added in. There is no `in`, method or `m[key] = x`.
- Records and list elements cannot be modified. Copy a record with changes: `Item(item, price: 5)`.
- Reserved names: the keywords and types shown here, plus `try`, `fail`, `size`, `append`, `splitText`, `joinText`, `toText`, `toInt` and `toJson`.
- Every path must return. An `if` chain with `else` counts when every branch returns. Code after a return in the same block is an error. An `if` without `else` needs a return after it.
- Loops: `for x in list` (any list expression), `for i in items.RangeInt(0, n)` from `std/collections.nave` and `while condition`, each closed with `end`. There is no `break` or `continue`: put the reason to stop in the condition, or return from a unit of its own. A unit that directly returns a call to itself uses no extra stack.
- Operators, tightest first: unary `-` `not`, then `*` `/` `%`, `+` `-`, comparisons (`==` `!=` `<` `<=` `>` `>=`), `and`, `or`. `and` and `or` skip the right side when the left decides. Write `not (a == b)`. Comparisons do not chain.
- Int `/` truncates and `%` takes the left sign. Int division by zero and an invalid list index stop the program. Int converts to Decimal automatically, never back: use `toInt`.
- `+` joins two Texts only, so convert numbers with `toText`. `==` works on Int, Decimal, Bool and Text, not on records or lists. `<` works on numbers and on two Texts.
- `[a, b]` infers its element type. `[]` works as an argument or field and after `set` and `=>`. Elsewhere an empty list needs its type: `var x = List[Int]()`. Text escapes: `\" \\ \n \r \t`.
- Lists index from 0: `values[i]`. Text cannot be indexed: use `splitText(text, "")`.
- Imports come first and are relative to the file. `"std/text.nave"` also finds the library from any folder. Use `alias.Name`. Only `export` declarations are visible. An alias cannot also be a variable name.
- A unit that reaches outside the program says so with a `uses` line between its inputs and `out`. The capabilities are `console`, `files`, `network`, `clock` and `native`. Write `uses console, files` when it calls units that use them, and leave the line out when none do. At most one such call fits in a statement.
- `do io.WriteLine("hi")` runs such a call and drops its result. It is an error when the result has an `ok` field.
- A call that can fail gives a record with `ok`, `value` and `error`. `try` takes the `value`, or returns from the unit:

```
let number = try text.ParseInt(part)                          # returns the failure; out can be another record type with ok and error
let number = try text.ParseInt(part) else "bad: " + error     # returns this instead
do try fs.Write(path, content)                                # only checks
let name = try http.QueryOf(request, "name") else Missing()   # Maybe records (present, value) always need else
```

- A unit with such an output returns a success as `=> number` and a failure as `=> fail "message"`, also after `else`: `try text.ParseInt(part) else fail "bad: " + error`. Only a Bool needs `core.OkBool(true)`. A new result type is `record ResultItems(ok: Bool, value: List[Item], error: Text)`, written as any record.
- `try` starts the right side of `let`, `var`, `set` or `do`, never `=>` or part of an expression. To go on after a failure, use plain `let` and look at `ok`. A record without `value` is taken whole.
- Use `exact.nave` or Int cents for money, not Decimal.
- The entry unit is `Main`. Its result is printed. Its inputs are command-line arguments of type Int, Decimal, Bool or Text.

## Built in

| Call | Result |
| --- | --- |
| `size(x)` | Length of a list or map, or code points in a Text |
| `append(list, value)` | New list with the value added |
| `map[key]`, `get(map, key, fallback)` | The value. Without a fallback, a missing key stops the program |
| `put(map, key, value)`, `remove(map, key)` | New map |
| `has(map, key)`, `keys(map)` | `Bool`, and the list of keys for a loop |
| `splitText(text, separator)` | `List[Text]`, keeping empty pieces. `""` gives one empty piece. An empty separator gives characters |
| `joinText(list, separator)` | `Text` |
| `toText(value)`, `toText(number, places)` | `Text`. Places are rounded, not cut off |
| `toInt(decimal)` | Truncated `Int` |
| `toJson(value)` | JSON `Text` of a record, list or other value. A `Maybe` record gives its value or `null` |
| `toJson(id: 7, tags: tags)` | JSON object with these names |

## Standard library

This page and [ai-libraries.md](ai-libraries.md) hold the exact contract of every exported unit and record. The test suite compares them with the source, so the library source has nothing to add. Do not open it.

Lines read like the compiler's own contracts: inputs with types, then `uses`, then `out`. Every library is a file that is imported by relative path, and calls need its alias, as in `text.Trim(name)`. A final `T` stands for `Int` or `Text`, so `SortT` means `SortInt` and `SortText`.

```
# core.nave, import "std/core.nave" as core
record MaybeT(present: Bool, value: T)
record ResultT(ok: Bool, value: T, error: Text)  # also ResultDecimal and ResultBool
SomeT(value: T) out MaybeT
NoneT() out MaybeT
OrT(item: MaybeT, fallback: T) out T  # the value, or fallback when absent
OkT(value: T) out ResultT
ErrT(error: Text) out ResultT
OkDecimal(value: Decimal) out ResultDecimal
ErrDecimal(error: Text) out ResultDecimal
OkBool(value: Bool) out ResultBool
ErrBool(error: Text) out ResultBool

# text.nave
IsEmpty(text: Text) out Bool
Contains(text: Text, part: Text) out Bool
StartsWith(text: Text, prefix: Text) out Bool
EndsWith(text: Text, suffix: Text) out Bool
IndexOf(text: Text, part: Text) out Int  # in characters, -1 if absent
Count(text: Text, part: Text) out Int
Slice(text: Text, start: Int, length: Int) out Text  # positions outside the text are ignored
Replace(text: Text, old: Text, new: Text) out Text  # every occurrence
Trim(text: Text) out Text
TrimStart(text: Text) out Text
TrimEnd(text: Text) out Text
Split(text: Text, separator: Text) out List[Text]
Lines(text: Text) out List[Text]
Characters(text: Text) out List[Text]
Join(values: List[Text], separator: Text) out Text
JoinLines(values: List[Text]) out Text
Repeat(text: Text, count: Int) out Text
PadLeft(text: Text, width: Int, fill: Text) out Text
PadRight(text: Text, width: Int, fill: Text) out Text
Surround(text: Text, before: Text, after: Text) out Text
Format(template: Text, values: List[Text]) out Text  # replaces each {}
FormatDecimal(value: Decimal, places: Int) out Text
ParseInt(text: Text) out core.ResultInt  # digits with an optional minus, nothing else. Too large is an error
ParseDecimal(text: Text) out core.ResultDecimal  # 12, -0.5, 1e3

# collections.nave
ContainsT(values: List[T], item: T) out Bool
IndexOfT(values: List[T], item: T) out Int  # -1 if absent
CountT(values: List[T], item: T) out Int
FirstT(values: List[T]) out core.MaybeT
LastT(values: List[T]) out core.MaybeT
ConcatT(first: List[T], second: List[T]) out List[T]
ReverseT(values: List[T]) out List[T]
SliceT(values: List[T], start: Int, length: Int) out List[T]
DistinctT(values: List[T]) out List[T]  # keeps the first of each
SortT(values: List[T]) out List[T]  # ascending, texts by code point
SumInt(values: List[Int]) out Int
MinimumInt(values: List[Int]) out core.MaybeInt
MaximumInt(values: List[Int]) out core.MaybeInt
RangeInt(start: Int, stop: Int) out List[Int]  # excludes stop

# math.nave
MinInt(a: Int, b: Int) out Int
MaxInt(a: Int, b: Int) out Int
ClampInt(value: Int, low: Int, high: Int) out Int
AbsInt(value: Int) out Int
SignInt(value: Int) out Int
IsEven(value: Int) out Bool
IsOdd(value: Int) out Bool
ModInt(value: Int, divisor: Int) out Int  # the divisor's sign, unlike %
GcdInt(a: Int, b: Int) out Int
LcmInt(a: Int, b: Int) out Int
PowInt(base: Int, exponent: Int) out Int
MinDecimal(a: Decimal, b: Decimal) out Decimal
MaxDecimal(a: Decimal, b: Decimal) out Decimal
ClampDecimal(value: Decimal, low: Decimal, high: Decimal) out Decimal
PowDecimal(base: Decimal, exponent: Int) out Decimal
PowReal(base: Decimal, exponent: Decimal) out Decimal
Atan2(y: Decimal, x: Decimal) out Decimal
# (value: Decimal) out Decimal: AbsDecimal Floor Ceil Round Truncate Sqrt Exp Log Log10 Atan
# (angle: Decimal) out Decimal, in radians: Sin Cos Tan
```

[ai-libraries.md](ai-libraries.md) has `io.nave` (console, line streams), `fs.nave` (files, paths), `http.nave` (server and client), `url.nave`, `net.nave` (TCP), `sqlite.nave` (databases), `time.nave`, `json.nave`, `exact.nave` (exact decimals) and `encoding.nave` (UTF-8, hex, Base64).

## Commands

```sh
nave check FILE [--fix]
nave edit FILE [--fix] [--test]
nave test FILE [NAME...]
nave run FILE [--entry UNIT] [--allow console,files] [ARGUMENTS...]
nave context FILE
nave context FILE NAME...
```

`FILE` is the entry file of the program. `check` shows every wrong line once as `file:line: message` with the line itself, so there is no need to open the file, and leaves out errors that only follow from others. Where the compiler found a correction that passes the check, it is a diff: put the `+` lines in place of the `-` line, or run `nave check FILE --fix` to have all of them written. Then change only the lines left.

`edit` changes units and records by name, wherever they are, and then checks the program. Prefer it to opening and editing files. It reads whole declarations, or the first line of one with the lines to take out and put in:

```sh
nave edit main.nave --fix <<'E'
unit Total
-    => item.price * count
+    => item.price * count + Shipping(count)
unit Shipping
    count: Int
    out Int
    => 5 + count
end
E
```

A whole declaration replaces the one with its name and keeps its `export` and the comment above it. A new name is added after the declaration before it in the text. Lines with a space in front show where a change belongs when a line stands there twice. Write `unit path/pricing.nave::Total` to choose one of several, `import` lines above the unit that needs them, and `delete Total` to remove one. When something does not fit, nothing is written.

Write tests beside the units. Each line that is no statement must be true, and `==` also compares lists and records here:

```text
test "total"
    Total(Item("Jam", 4), 3) == 12
    Names([Item("Jam", 4)]) == ["Jam"]
end
```

`nave test main.nave`, or `--test` after an edit, runs only the tests that a change can affect. A failure reads `main.nave:9: Total(Item("Jam", 4), 3) is 7, not 12`.

To find what a change affects, use `context` with names instead of searching the text and opening files. One command takes all units, records and fields that will change, as in `nave context main.nave Total Item.price Base`. It prints each one with its source, the contracts it uses and the whole units that use it, so there is no need to open their files. It knows which record a field belongs to. Units that are alike in several files appear once with all their places, and `_` marks texts and numbers that differ. Long units are shown only as the lines that matter. Add `--source` to see them whole, or `--lines` to see only lines. To add a field to a record, name the record. To change the meaning of a field, name the field. Write `pricing.Total` or `path/pricing.nave::Total` to choose one file. It works while the program has errors. Without names, `context` lists every unit with its inputs and output, which is long for a large program.
