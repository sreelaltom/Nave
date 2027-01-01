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

- Types: `Int` (64-bit, wraps), `Decimal` (binary float), `Bool` (`true`, `false`), `Text`, `List[T]`, records. No null, generics, lambdas, methods or classes.
- `let` is immutable. `var` is changed with `set`. Types are inferred. A name cannot be declared again while it is in scope, including as a loop variable. Separate blocks and loop passes can reuse names.
- Declarations can be in any order.
- Name all arguments of a call, in any order, or none: `Item(price: 4, name: "Jam")`. `Item("Jam", price: 4)` is an error. Name them when neighbours share a type. Swapped names such as `Size(height, width)` are an error.
- Records and list elements cannot be modified. Copy a record with changes: `Item(item, price: 5)`.
- Reserved names: the keywords and types shown here, plus `try`, `size`, `append`, `splitText`, `joinText`, `toText` and `toInt`.
- Every path must return. An `if` chain with `else` counts when every branch returns. Code after a return in the same block is an error. An `if` without `else` needs a return after it.
- There is no `while`, `break` or `continue`. Use `for x in list` (any list expression), count with `for i in items.RangeInt(0, n)` from `std/collections.nave`, return early, or recurse. A unit that directly returns a call to itself uses no extra stack.
- Operators, tightest first: unary `-` `not`, then `*` `/` `%`, `+` `-`, comparisons (`==` `!=` `<` `<=` `>` `>=`), `and`, `or`. `and` and `or` skip the right side when the left decides. Write `not (a == b)`. Comparisons do not chain.
- Int `/` truncates and `%` takes the left sign. Int division by zero and an invalid list index stop the program. Int converts to Decimal automatically, never back: use `toInt`.
- `+` joins two Texts only, so convert numbers with `toText`. `==` works on Int, Decimal, Bool and Text, not on records or lists. `<` works on numbers only.
- `[a, b]` infers its element type. An empty list needs its type: `List[Int]()`. Text escapes: `\" \\ \n \r \t`.
- Lists index from 0: `values[i]`. Text cannot be indexed: use `splitText(text, "")`.
- Imports come first and are relative to the file. Use `alias.Name`. Only `export` declarations are visible. An alias cannot also be a variable name.
- A unit that reaches outside the program says so with a `uses` line between its inputs and `out`. The capabilities are `console`, `files`, `network`, `clock` and `native`. Write `uses console, files` when it calls units that use them, and leave the line out when none do. At most one such call fits in a statement.
- `do io.WriteLine("hi")` runs such a call and drops its result. It is an error when the result has an `ok` field.
- A call that can fail gives a record with `ok`, `value` and `error`. `try` takes the `value`, or returns from the unit:

```
let number = try text.ParseInt(part)                          # returns the failure; out can be any record with ok and error
let number = try text.ParseInt(part) else "bad: " + error     # returns this instead
do try fs.Write(path, content)                                # only checks
let name = try http.QueryOf(request, "name") else Missing()   # Maybe records (present, value) always need else
```

- `try` starts the right side of `let`, `var`, `set` or `do`, never `=>` or part of an expression. To go on after a failure, use plain `let` and look at `ok`. A record without `value` is taken whole.
- Use `exact.nave` or Int cents for money, not Decimal.
- The entry unit is `Main`. Its result is printed. Its inputs are command-line arguments of type Int, Decimal, Bool or Text.

## Built in

| Call | Result |
| --- | --- |
| `size(x)` | Length of a list, or code points in a Text |
| `append(list, value)` | New list with the value added |
| `splitText(text, separator)` | `List[Text]`, keeping empty pieces. `""` gives one empty piece. An empty separator gives characters |
| `joinText(list, separator)` | `Text` |
| `toText(value)`, `toText(number, places)` | `Text`. Places are rounded, not cut off |
| `toInt(decimal)` | Truncated `Int` |

## Standard library

This page and the library page list every unit and record of the libraries, so their source does not need to be read. Each file is imported by relative path. A final `T` stands for `Int` or `Text`, so `ContainsT` means `ContainsInt` and `ContainsText`.

- `text.nave`: `IsEmpty(text)`, `Contains(text, part)`, `StartsWith(text, prefix)`, `EndsWith(text, suffix)`, `IndexOf(text, part)` (-1 if absent), `Count(text, part)`, `Slice(text, start, length)`, `Replace(text, old, new)`, `Trim(text)`, `TrimStart(text)`, `TrimEnd(text)`, `Split(text, separator)`, `Lines(text)`, `Characters(text)`, `Join(values, separator)`, `JoinLines(values)`, `Repeat(text, count)`, `PadLeft(text, width, fill)`, `PadRight(text, width, fill)`, `Surround(text, before, after)`, `Format("{} of {}", values)` (values are `List[Text]`), `FormatDecimal(value, places)`, `ParseInt(text)`, `ParseDecimal(text)` (`ResultT`, no spaces allowed)
- `math.nave`, Int: `MinInt(a, b)`, `MaxInt(a, b)`, `ClampInt(value, low, high)`, `AbsInt(value)`, `SignInt(value)`, `IsEven(value)`, `IsOdd(value)`, `ModInt(value, divisor)` (divisor's sign), `GcdInt(a, b)`, `LcmInt(a, b)`, `PowInt(base, exponent)`
- `math.nave`, Decimal: `MinDecimal(a, b)`, `MaxDecimal(a, b)`, `ClampDecimal(value, low, high)`, `AbsDecimal(value)`, `Floor(value)`, `Ceil(value)`, `Round(value)`, `Truncate(value)` (all return Decimal), `PowDecimal(base, exponent)` (Int exponent), `PowReal(base, exponent)`, `Sqrt(value)`, `Exp(value)`, `Log(value)`, `Log10(value)`, `Sin(angle)`, `Cos(angle)`, `Tan(angle)`, `Atan(value)`, `Atan2(y, x)`
- `collections.nave`: `ContainsT(values, item)`, `IndexOfT(values, item)` (-1 if absent), `CountT(values, item)`, `FirstT(values)`, `LastT(values)`, `ConcatT(first, second)`, `ReverseT(values)`, `SliceT(values, start, length)`, `DistinctT(values)`, `SumInt(values)`, `SortInt(values)`, `MinimumInt(values)`, `MaximumInt(values)`, `RangeInt(start, stop)` (excludes stop)
- `core.nave`: records `MaybeT` (`present: Bool`, `value: T`) and `ResultT` (`ok: Bool`, `value: T`, `error: Text`), made with `SomeT(value)`, `NoneT()`, `OkT(value)`, `ErrT(error)`. `OrT(item, fallback)` unwraps a `MaybeT`. `First`, `Last`, `Minimum` and `Maximum` return a `MaybeT`. `OkDecimal(value)`, `ErrDecimal(error)`, `OkBool(value)` and `ErrBool(error)` make `ResultDecimal` and `ResultBool`.
- Also `io.nave` (console, line streams), `fs.nave` (files, paths), `http.nave` (server and client), `url.nave`, `net.nave` (TCP), `sqlite.nave` (databases), `time.nave`, `json.nave`, `exact.nave` (exact decimals) and `encoding.nave` (UTF-8, hex, Base64). Their units are listed in [ai-libraries.md](ai-libraries.md).

## Commands

```sh
nave check FILE
nave run FILE [--entry UNIT] [--allow console,files] [ARGUMENTS...]
nave context FILE
nave context FILE --unit NAME --edit
```

`context FILE` lists every unit, including imported ones, with its inputs and output. `context --edit` prints one unit or record with the contracts it uses and the lines that use it. Select an imported one with `alias.Name`, or a private one with `path/file.nave::Name`. It works while the program has errors. Run `check` after every edit. It reports the first error in each unit as `file:line: message`.
