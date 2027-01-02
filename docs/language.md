# Language reference

This page describes every feature of Nave with an example. If you are new, read [Getting started](getting-started.md) first. The [grammar](grammar.md) gives the exact syntax.

Programs followed by an output block are run by the test suite, which checks the output.

- [Source files](#source-files)
- [Units](#units)
- [Types](#types)
- [Numbers](#numbers)
- [Text](#text)
- [Lists](#lists)
- [Maps](#maps)
- [Records](#records)
- [Named arguments](#named-arguments)
- [Local values](#local-values)
- [Conditions](#conditions)
- [Failures](#failures)
- [Loops and recursion](#loops-and-recursion)
- [Tests](#tests)
- [Memory](#memory)
- [Operators](#operators)
- [Built-in operations](#built-in-operations)
- [Modules](#modules)
- [Capabilities](#capabilities)
- [External units](#external-units)
- [Error messages](#error-messages)
- [Reserved names](#reserved-names)

## Source files

Nave programs are UTF-8 text files, conventionally ending in `.nave`. A line that is not valid UTF-8 is an error, and a byte order mark at the start is ignored. A file contains imports, then units and records in any order. Declarations may refer to units or records declared later.

Each statement occupies one line. Blocks end with `end`. Indentation is for readability. A `#` outside a text literal starts a comment.

Names begin with a letter or underscore and continue with letters, digits or underscores. By convention, units and records start with a capital letter, and inputs and values with a small one.

## Units

A unit declares its inputs, its output type after `out`, and its body. `=>` returns a value. Calls give the inputs in declaration order or [by name](#named-arguments).

```nave
# Comments directly above a unit appear in its AI context.
unit Greet
    name: Text
    excited: Bool
    out Text
    if excited
        => "Hello, " + name + "!"
    end
    => "Hello, " + name
end

unit Main
    out Text
    => Greet("Alex", true)
end
```

```output
Hello, Alex!
```

Every path through a unit must return. Statements after a return in the same block are an error.

The entry unit is `Main` unless `--entry` names another. Its inputs come from the command line and can be Int, Decimal, Bool or Text. Its result can have any type and is printed followed by a newline. Lists print as `[1, 2]` and records as `{name: Alex, age: 24}`.

### Generic units

A single capital letter as the type of an input stands for any type. The output can use the letters that the inputs have.

```nave
record Item
    name: Text
    price: Int
end

unit Pick
    yes: Bool
    first: T
    second: T
    out T
    if yes
        => first
    end
    => second
end

unit Pair
    value: T
    out List[T]
    => [value, value]
end

unit Main
    out Text
    let item = Pick(false, Item("Tea", 3), Item("Jam", 4))
    => item.name + toText(size(Pair(2.5))) + Pick(true, "a", "b")
end
```

```output
Jam2a
```

Each call decides what the letters are, and there is nothing to write for it. All inputs with the same letter must have the same type, except that an Int goes with a Decimal. An empty list needs its type when no other input shows it, as in `items.Reverse(List[Int]())`.

The compiler makes a copy of the unit for each set of types, so generic units are as fast as others. What the body does must work for the types of the calls. Otherwise the message names them:

```text
main.nave:10: cannot compare Item and Item, compare their fields or elements (with T as Item in the call on line main.nave:18)
```

A unit that no call uses is checked with Int. Records, external units and the entry unit cannot be generic.

## Types

| Type | Meaning | Example |
| --- | --- | --- |
| `Int` | Signed 64-bit integer | `42` |
| `Decimal` | Binary64 floating point | `2.5`, `1e3` |
| `Bool` | Truth value | `true`, `false` |
| `Text` | UTF-8 text | `"Hello"` |
| `List[T]` | Ordered values of type `T` | `[1, 2, 3]` |
| `Map[Key, T]` | Values of type `T` by Int or Text key | `Map[Text, Int]("a": 1)` |
| Record name | Named fields | `User("Alex", 24)` |

Types are checked before the program runs. An `Int` becomes a `Decimal` where a Decimal is expected. No other conversion is automatic. There is no null value. Use `MaybeInt` or `MaybeText` from [std.core](standard-library.md#core) for a value that may be absent.

## Numbers

```nave
unit Main
    out List[Int]
    => [7 + 2, 7 - 2, 7 * 2, 7 / 2, 7 % 2, -7 / 2, -7 % 2, 2 + 3 * 4, (2 + 3) * 4]
end
```

```output
[9, 5, 14, 3, 1, -3, -1, 14, 20]
```

Int `/` truncates toward zero, and `%` gives the remainder with the sign of the left operand. Addition, subtraction, multiplication and negation wrap modulo 2^64. Dividing the minimum Int by -1 also wraps. Dividing an Int by zero stops the program.

```nave
unit Main
    out List[Decimal]
    => [7 / 2.0, 1 + 0.5, 0.1 + 0.2, 1.0 / 0, toInt(2.9)]
end
```

```output
[3.5, 1.5, 0.30000000000000004, inf, 2]
```

If either operand is a Decimal, the result is a Decimal. Decimal uses binary rounding, so values such as 0.1 are approximate and unsuitable for exact financial calculations. Use [std.exact](standard-library.md#exact) or Int cents for money. A Decimal is written with the fewest digits that read back as the same number, so 0.1 stays `0.1`. Decimal operations may give infinities or NaN, and NaN is unequal to itself. `%` accepts Int operands only.

`toInt(decimal)` truncates toward zero and stops the program when the result does not fit an Int. To round instead, use `Round` from [std.math](standard-library.md#math).

## Text

```nave
unit Main
    out Text
    let name = "Zoë"
    => "Name:\t" + name + "\n" + "Quoted: \"" + name + "\""
end
```

```output
Name:	Zoë
Quoted: "Zoë"
```

Text literals use double quotes with the escapes `\"`, `\\`, `\n`, `\r` and `\t`. `+` joins two Texts. `==` and `!=` compare their bytes. `<`, `<=`, `>` and `>=` order them by code point, so capital letters come before small ones. Text cannot contain a null byte.

```nave
unit Main
    out List[Text]
    let parts = splitText("red,green,,blue", ",")
    let joined = joinText(parts, "/")
    => [toText(size(parts)), joined, toText(size("Zoë")), toText(2.5), toText(2.5, 2), toText(true)]
end
```

```output
[4, red/green//blue, 3, 2.5, 2.50, true]
```

`splitText` keeps empty pieces. An empty separator splits into characters, which is how to reach a single character. `size` counts Unicode code points, not bytes or visible letters made of several code points.

```nave
unit Main
    out Text
    let letters = splitText("héllo", "")
    => letters[1]
end
```

```output
é
```

Each `+` copies both Texts. To build long text in a loop, append pieces to a list and join them once.

## Lists

```nave
unit Main
    out List[Int]
    let values = [10, 20, 30]
    let longer = append(values, 40)
    => [values[0], size(values), size(longer), longer[size(longer) - 1]]
end
```

```output
[10, 3, 4, 40]
```

List literals infer their element type. An empty list needs its type, as in `List[Int]()`. Write `[]` where the type is known: as an argument, a field, a value for `append`, after `set` and after `=>`. `List[Decimal](1, 2.5)` states the type of other lists. A literal that mixes Int and Decimal is a `List[Decimal]`. Lists may contain records or other lists.

```nave
unit Main
    out List[List[Int]]
    var grid = List[List[Int]]()
    for start in [1, 4]
        set grid = append(grid, [start, start + 1, start + 2])
    end
    => append(grid, List[Int]())
end
```

```output
[[1, 2, 3], [4, 5, 6], []]
```

Indexes start at zero. An index outside the list stops the program. Lists cannot be modified in place. `append(list, value)` returns a list with one more element and leaves the original unchanged. Repeatedly appending to the newest list is efficient because lists share storage. Appending to an older list copies it. Lists cannot be compared with `==`.

## Maps

A map holds values by key. `Map[Text, Int]` has Text keys and Int values. Keys are Int or Text, and values have any type.

```nave
unit CountWords
    words: List[Text]
    out Map[Text, Int]
    var counts = Map[Text, Int]()
    for word in words
        set counts = put(counts, word, get(counts, word, 0) + 1)
    end
    => counts
end

unit Main
    out Text
    let counts = CountWords(splitText("tea jam tea", " "))
    var lines = List[Text]()
    for word in keys(counts)
        set lines = append(lines, word + " " + toText(counts[word]))
    end
    => joinText(lines, ", ")
end
```

```output
tea 2, jam 1
```

`Map[Text, Int]()` is empty, and `Map[Text, Int]("a": 1, "b": 2)` starts with entries. The types are always written.

| Operation | Result |
| --- | --- |
| `map[key]` | The value. A key that is not in the map stops the program with a message that names the key |
| `get(map, key, fallback)` | The value, or the fallback, which is always evaluated |
| `has(map, key)` | Whether the key is in the map |
| `put(map, key, value)` | A map with this entry added or replaced |
| `remove(map, key)` | A map without this key. The same map if it is not there |
| `keys(map)` | The list of keys |
| `size(map)` | The number of entries |

Like other values, a map does not change. `put` and `remove` return a new map, and the original keeps its entries.

```nave
unit Main
    out List[Map[Text, Int]]
    let first = Map[Text, Int]("a": 1, "b": 2)
    let second = put(remove(first, "a"), "c", 3)
    => [first, second]
end
```

```output
[{a: 1, b: 2}, {b: 2, c: 3}]
```

Keys keep the order in which they were first added. Replacing a value does not move its key. A key that is removed and added again goes to the end. Use `SortText(keys(map))` from [std.collections](standard-library.md#collections) for another order.

Finding a key takes about the same time in a map of any size. Changing the newest map is fast, because it shares storage with the one before or is changed in place when nothing else refers to it. Changing an older map copies it, as with lists, so avoid changing the same large map again and again in different ways. Maps cannot be compared with `==`, and `for` needs `keys(map)`. Names such as `get` and `keys` are not reserved. A unit of the program with such a name is called instead.

## Records

```nave
record Address
    city: Text
end

record User
    name: Text
    age: Int
    address: Address
end

unit Birthday
    user: User
    out User
    => User(user.name, user.age + 1, user.address)
end

unit Main
    out User
    let user = Birthday(User("Alex", 24, Address("Kochi")))
    => user
end
```

```output
{name: Alex, age: 25, address: {city: Kochi}}
```

Create a record by calling its name with all fields, in order or [by name](#named-arguments). Read a field with `value.field`, which can be chained as in `user.address.city`. Fields cannot be changed, so [copy the record](#copying-a-record-with-changes) instead. Records cannot be compared with `==`.

A record can hold a list or map of its own type, which makes trees. These may be empty, so a smallest value exists. A record cannot contain itself directly or through a field of another record.

```nave
record Folder
    name: Text
    files: Int
    folders: List[Folder]
end

unit CountFiles
    folder: Folder
    out Int
    var total = folder.files
    for inner in folder.folders
        set total = total + CountFiles(inner)
    end
    => total
end

unit Main
    out Int
    let notes = Folder("notes", 3, [])
    => CountFiles(Folder("home", 2, [notes, Folder("old", 1, [notes])]))
end
```

```output
9
```


### Copying a record with changes

Give an existing record first, then the fields that differ by name. The other fields keep their values, and the original record is unchanged.

```nave
record Account
    owner: Text
    balance: Int
    frozen: Bool
end

unit Deposit
    account: Account
    amount: Int
    out Account
    => Account(account, balance: account.balance + amount)
end

unit Main
    out List[Account]
    let first = Account("Asha", 100, false)
    => [first, Deposit(first, 50), Account(Deposit(first, 5), frozen: true)]
end
```

```output
[{owner: Asha, balance: 100, frozen: false}, {owner: Asha, balance: 150, frozen: false}, {owner: Asha, balance: 105, frozen: true}]
```

A copy keeps working when a field is added to the record. The first value may be any expression of the record's type and is evaluated once. To change a field of a nested record, copy both, as in `User(user, address: Address(user.address, city: "Kochi"))`.

A record can also be made from a [database row](standard-library.md#rows-as-records), as in `Account(row)`.

### Records as JSON

`toJson(value)` writes a value as JSON. A record becomes an object with its fields in order, a list an array, and a map an object with its keys in order. Int keys are written as texts. With names, `toJson` writes an object without a record.

```nave
import "std/core.nave" as core
import "std/json.nave" as json

record Item
    name: Text
    price: Decimal
    note: core.MaybeText
    sizes: List[Int]
end

unit Main
    out List[Text]
    let tea = Item("Tea \"Assam\"", 2.5, core.NoneText(), [1, 2])
    => [toJson([tea]), toJson(count: 1, first: tea.name, sold: true, raw: json.Raw("{\"7\":[]}"))]
end
```

```output
[[{"name":"Tea \"Assam\"","price":2.5,"note":null,"sizes":[1,2]}], {"count":1,"first":"Tea \"Assam\"","sold":true,"raw":{"7":[]}}]
```

A record with only the fields `present: Bool` and `value`, such as `core.MaybeText`, becomes its value or `null`. A record with the single field `json: Text`, such as `json.Raw`, is finished JSON and is inserted unchanged. The result of `toJson` is a Text, so put nested objects in records, or in `json.Raw`. A Decimal that is infinite or not a number becomes `null`.

## Named arguments

Unit inputs and record fields can be given by name, in any order.

```nave
record Shift
    hours: Int
    rate: Int
end

unit Pay
    shift: Shift
    bonus: Int
    out Int
    => shift.hours * shift.rate + bonus
end

unit Main
    out Int
    let shift = Shift(rate: 20, hours: 8)
    => Pay(shift, bonus: 5) + Pay(bonus: 1, shift: shift)
end
```

```output
326
```

Arguments without a name come first and fill the first positions. Once one is named, the rest must be named too, as in `Pay(shift, bonus: 5)`. The values are evaluated in declaration order, whatever order they are written in. Built-in operations and lists do not accept names.

Use names when neighbouring inputs have the same type, since the compiler cannot see that two such values are in the wrong order. It reports one common case. When plain values have the names of each other's positions, as in `Shift(rate, hours)` or `Shift(old.rate, old.hours)`, it stops with `rate and hours look swapped, reorder them or name the arguments: Shift(hours: Int, rate: Int)`. If the order is intended, write `Shift(hours: rate, rate: hours)`.

## Local values

`let` binds a value that cannot change. `var` binds one that `set` can replace with a value of the same type.

```nave
unit Main
    out Int
    let step = 5
    var count = 1
    set count = count + step
    set count = count * 2
    => count
end
```

```output
12
```

A name cannot be declared again while it is in scope. Names declared inside a branch or loop end with it, so separate blocks can reuse a name.

## Conditions

`if` requires a Bool. Add `else if` branches and an `else` block as needed. One `end` closes the whole chain.

```nave
unit Grade
    score: Int
    out Text
    if score < 0 or score > 100
        => "invalid"
    else if score >= 50
        => "pass"
    end
    => "fail"
end

unit Main
    out List[Text]
    => [Grade(80), Grade(20), Grade(101)]
end
```

```output
[pass, fail, invalid]
```

An `if` without `else` may run no branch, so a return must follow it.

`and` and `or` combine Bool values, and `not` reverses one. They evaluate the right side only when the left side does not decide the result, which makes the index below safe.

```nave
unit StartsWithZero
    values: List[Int]
    out Bool
    => size(values) > 0 and values[0] == 0
end

unit Main
    out List[Bool]
    => [StartsWithZero([0, 1]), StartsWithZero(List[Int]()), not (1 == 2)]
end
```

```output
[true, false, true]
```

`not` binds tightly, so use parentheses when negating a comparison, such as `not (a == b)`.

## Failures

A unit that can fail returns a record with `ok: Bool`, `value` and `error: Text`, such as `core.ResultInt`. `try` takes its `value`. When `ok` is false, the unit returns at once.

```nave
import "std/core.nave" as core
import "std/text.nave" as text

unit Sum
    parts: List[Text]
    out core.ResultInt
    var total = 0
    for part in parts
        let number = try text.ParseInt(part)
        set total = total + number
    end
    => total
end

unit Describe
    parts: List[Text]
    out Text
    let total = try Sum(parts) else "no sum, " + error
    => "sum " + toText(total)
end

unit Main
    out List[Text]
    => [Describe(["4", "5"]), Describe(["4", "x"])]
end
```

```output
[sum 9, no sum, not a whole number: x]
```

- In such a unit, `=> total` returns a success. The language adds `ok` and `error` when the output has exactly these three fields and the value has the type of `value`. This does not apply to a Bool value, which could be meant as `ok`, or after `else`.
- `=> fail "message"` returns a failure. The other fields are zero, false or empty. It also follows `else`, as in `else fail path + ": " + error`.
- Without `else`, `try` returns the failure. Its own output must be a record with `ok: Bool` and `error: Text`. It gets `ok` false and the same `error`, and its other fields are zero, false or empty.
- With `else`, the unit returns the expression after it. In that expression, `error` is the message of the failure.
- `try` also accepts a record with `present: Bool`, such as `core.MaybeText`. It has no message to pass on, so it always needs `else`.
- A record without a `value` field is taken as a whole.
- `do try` only checks for a failure, as in `do try fs.Write(path, content)`.
- `try` comes first in a `let`, `var`, `set` or `do`. It cannot be part of a larger expression or follow `=>`. When the unit's output has the same type, return the result itself.

To go on after a failure, use `let` without `try` and look at `ok`. Before a `try` returns, nothing is undone. See [SQLite](standard-library.md#sqlite) for changes that belong together.

## Loops and recursion

`for` visits each element of a list in order. The loop variable cannot be changed. A return inside a loop leaves the unit.

```nave
unit FirstNegative
    values: List[Int]
    out Int
    for value in values
        if value < 0
            => value
        end
    end
    => 0
end

unit Main
    out Int
    => FirstNegative([4, -2, 7, -9])
end
```

```output
-2
```

Count with `RangeInt` from [std.collections](standard-library.md#collections), as in `for i in items.RangeInt(0, 10)`.

`while` repeats its statements as long as a condition holds. The condition is checked before each round.

```nave
unit Main
    out Int
    var n = 1000
    var steps = 0
    while n > 1
        set n = n / 2
        set steps = steps + 1
    end
    => steps
end
```

```output
9
```

`while true` only ends with a return, so no return is needed after it. There is no `break` or `continue`. Put the reason to stop in the condition, or move the loop to a unit of its own that returns.

Recursion can repeat as well.

```nave
unit Halvings
    n: Int
    steps: Int
    out Int
    if n <= 1
        => steps
    end
    => Halvings(n / 2, steps + 1)
end

unit Main
    out Int
    => Halvings(1000, 0)
end
```

```output
9
```

A unit that directly returns a call to itself uses no extra stack, so it can repeat without limit. Other deep recursion can exhaust the stack, which stops the program with a message.

## Tests

A `test` stands beside the units of a file. Each line that is not a statement must be true.

```nave
unit Discounted
    price: Int
    percent: Int
    out Int
    => price - price * percent / 100
end

test "discounts"
    Discounted(200, 10) == 180
    Discounted(0, 10) == 0
    for percent in [0, 50, 100]
        Discounted(100, percent) <= 100
    end
end

unit Main
    out Int
    => Discounted(50, 20)
end
```

```output
40
```

`nave test FILE` runs the tests of the program and prints `OK, 1 test`. A line that is not true ends its test, and the message says what was found.

```text
main.nave:9: Discounted(200, 10) is 190, not 180
1 of 1 test failed
```

- In tests, `==` and `!=` also compare lists, maps and records, by everything in them. Elsewhere they only compare numbers, texts and Bools.
- `try` without `else` takes a value, and fails the test when there is none.
- Tests can use every capability and need no `uses` line.
- Each test runs in a process of its own, for at most 10 seconds. A test that stops the program does not stop the others.
- A test that passed is not run again until its text, or a unit or record that it depends on, changes. The message then counts it as `unchanged`. Tests whose units use a capability always run, one after the other. `--all` runs all.
- `nave test FILE Discounted` runs the tests that call this unit or have the word in their name.

Tests are checked with the rest of the program, but they are not part of what `nave run` and `nave build` make. Tests in library files are not run.

## Memory

Values need no cleanup. Nave frees the memory of a value some time after the program can no longer reach it, and programs cannot observe when. A value stays as long as a local value, an input, a list or a record refers to it. A program that needs more memory than is available stops with `nave: allocation failed`. See the [compiler guide](compiler.md#memory) for details.

## Operators

From tightest to loosest

| Operators | Operands | Result |
| --- | --- | --- |
| `-` `+` (unary), `not` | Number, Bool | Same type |
| `*` `/` | Numbers | Int or Decimal |
| `%` | Int | Int |
| `+` `-` | Numbers, or `+` for two Texts | Int, Decimal or Text |
| `<` `<=` `>` `>=` | Numbers, or two Texts | Bool |
| `==` `!=` | Numbers, two Bools or two Texts | Bool |
| `and` | Bool | Bool |
| `or` | Bool | Bool |

Texts are ordered by the code points of their characters, so `"Z" < "a"` and `"a" < "ab"` are true. Comparisons do not chain, so write `a < b and b < c`. Parentheses group any expression.

## Built-in operations

These are available without an import. Each row is run by the test suite.

| Operation | Result type | Example | Result |
| --- | --- | --- | --- |
| `size(list)` | Int | `size([4, 5])` | `2` |
| `size(text)` | Int | `size("é!")` | `2` |
| `append(list, value)` | List[Int] | `append([1, 2], 3)` | `[1, 2, 3]` |
| `splitText(text, separator)` | List[Text] | `splitText("a-b", "-")` | `[a, b]` |
| `joinText(list, separator)` | Text | `joinText(["a", "b"], "-")` | `a-b` |
| `toText(value)` | Text | `toText(1.5)` | `1.5` |
| `toText(number, places)` | Text | `toText(2, 2)` | `2.00` |
| `toInt(decimal)` | Int | `toInt(-2.9)` | `-2` |
| `toJson(value)` | Text | `toJson(["a", "b"])` | `["a","b"]` |
| `toJson(name: value, ...)` | Text | `toJson(id: 7, done: false)` | `{"id":7,"done":false}` |

`toText(value)` accepts Int, Decimal, Bool or Text and gives the text the program would print. `toText(number, places)` rounds to between 0 and 100 decimal places. `splitText("", ",")` gives one empty piece, and `splitText("", "")` gives an empty list. `joinText` measures the result and allocates it once. See [Records as JSON](#records-as-json) for `toJson`.

## Modules

Each file is a module. Put imports before declarations and give each import a local alias. Paths are relative to the importing file. A path that starts with `std/` leads to the [standard library](standard-library.md) of the compiler, unless there is such a file beside the importing one. Only declarations marked `export` can be referenced from another file. With `pricing.nave` containing

```nave
export record Item
    name: Text
    price: Decimal
end

export unit Total
    item: Item
    quantity: Int
    out Decimal
    => item.price * quantity
end
```

another file in the same directory can use it.

```nave
import "pricing.nave" as pricing

unit Count
    items: List[pricing.Item]
    out Int
    => size(items)
end

unit Main
    out Text
    let tea = pricing.Item("Tea", 2.5)
    => toText(pricing.Total(tea, 4)) + " for " + toText(Count([tea]))
end
```

```output
10 for 1
```

Use `alias.Name` for exported units and types, including inside `List[alias.Type]`. Names without `export` are private to their file. An import alias cannot be reused as a local name. A file can be imported through several paths, but import cycles are rejected.

## Capabilities

Most units only compute a result. A unit that reaches outside the program says so with a `uses` line between its inputs and `out`.

```nave
import "std/fs.nave" as fs
import "std/io.nave" as io

unit FirstLine
    path: Text
    uses files
    out Text
    let file = fs.Read(path)
    if file.ok
        => splitText(file.value, "\n")[0]
    end
    => file.error
end

unit Main
    uses console, files
    out Text
    do io.WriteLine("Looking")
    => FirstLine("missing.txt")
end
```

```output
Looking
missing.txt: No such file or directory
```

| Capability | Allows |
| --- | --- |
| `console` | Standard input, output and error |
| `files` | Files and directories |
| `network` | Connections to other programs and computers, including waiting for them |
| `clock` | Reading the time, waiting and random values |
| `native` | Effects of other libraries that the four above do not describe |

A unit must name every capability of the units it calls, and only those, so the line always shows what a unit can do without reading the units below it. The line is part of the contract in [AI context](ai-context.md). Without it, a unit gives the same result for the same inputs and changes nothing outside.

At most one call in a statement can use a capability, so that the order of effects is the order of the lines. Put other results in a `let` first. `and` and `or` can still skip such a call on their right side.

`do` runs a call for its effect and drops the result. It is an error when the call has no effect, or when the result is a record with an `ok: Bool` field, because a failure would go unnoticed. Use [`do try`](#failures) to return the failure, or `let` and check `ok`.

`nave run --allow console,files` refuses to run a program whose entry unit uses anything else. See [Interoperability](interoperability.md#limits-of-capabilities) for what this does and does not protect against.

## External units

An external unit has no Nave body. It names a function in a C library.

```nave
unit Hypotenuse
    a: Decimal
    b: Decimal
    uses nothing
    out Decimal
    from "libm.so.6" call double hypot
end

unit Main
    out Decimal
    => Hypotenuse(3, 4)
end
```

```output
5
```

The `uses` line is required. `uses nothing` states that the function only computes its result, which the compiler cannot verify. Callers treat an external unit like any other. See [Interoperability](interoperability.md) for result kinds, types and responsibilities.

## Error messages

The compiler shows every line with a mistake in the same form: `file:line: message`, and below it the line as a small diff. A line that starts with `-` is wrong, and the lines that start with `+` take its place. A line that starts with a space stays as it is.

```text
main.nave:1: text is not imported
+import "std/text.nave" as text
 record Item
main.nave:8: unknown field prise, Item has name, price
-    => text.Trim(item.name) + ": " + item.prise
+    => text.Trim(item.name) + ": " + toText(item.price)
main.nave:19: Total expects 2 inputs, got 1: Total(items: List[Item], tax: Decimal) out Decimal
     let total = Total(items)
```

A correction is shown only after the compiler checked the whole program with all corrections in place. Then the line has no other mistake, and the corrections cause none elsewhere. It can need several steps, as in line 8 above, and the message names the first. Corrections can still differ from what you meant, above all those of a name that is only similar. `nave check FILE --fix` writes all of them into the files, shows them with `fixed` before each, and prints `OK` when no mistake is left.

The output leaves out mistakes that only follow from another one, such as the use of a value whose own line is wrong, and names an unknown value once in each unit. When the blocks of a unit do not close correctly, the rest of that unit is not checked. Run `nave check` again after changing the lines without a correction. At most 20 mistakes are shown, and then how many more there are. Each statement below is checked by the test suite.

| Statement | Message | Correction |
| --- | --- | --- |
| `let x = nmae` | `unknown value nmae` |  |
| `let x = Missing(1)` | `unknown unit Missing` |  |
| `let x = text.Trim("a")` | `text is not imported` | `import "std/text.nave" as text` |
| `let x = Main(a: 1)` | `Main has no input a: Main() out Int` |  |
| `let x = Main(1)` | `Main expects 0 inputs, got 1: Main() out Int` |  |
| `let x = "Total: " + 5` | `expected numeric operands or Text + Text, got Text and Int` | `let x = "Total: " + toText(5)` |
| `let x = size(5)` | `size requires Text, List or Map` |  |
| `let x = [1, "a"]` | `list expects Int, got Text` |  |
| `let x = []` | `empty list needs a type, such as List[Int]()` |  |
| `let x = 1.5 % 2` | `% requires Int operands` |  |
| `let x = "a" < 2` | `cannot compare Text and Int` |  |
| `let x = 1 < 2 < 3` | `unexpected token <, comparisons do not chain, join two with and` |  |
| `let x = 1 and true` | `and requires Bool operands` |  |
| `let size = 1` | `invalid or reserved name size` |  |
| `set x = 1` | `x has no value yet` | `let x = 1` |
| `x = 1` | `use let for a new value or set to change a var` | `let x = 1` |
| `let x = 1 in Map[Int, Int]()` | `unexpected token in` | `let x = has(Map[Int, Int](), 1)` |
| `let x = {"a": 1}` | `unexpected character {` | `let x = Map[Text, Int]("a": 1)` |
| `return 1` | `use => to return a value` | `=> 1` |
| `let x = [1, 2` | `missing ], a statement must fit on one line` |  |
| `=> "text"` | `expected Int, got Text` |  |
| `=> fail "no"` | `fail needs an output with ok and error, such as core.ResultText, not Int` |  |
| `let x = toJson(1, 2)` | `toJson takes one value, or a name for every value to write an object` |  |
| `do 1 + 2` | `do needs a call that uses a capability, this expression has no effect` |  |
| `let x = true && false` | `unexpected character &` | `let x = true and false` |
| `let x = 'a'` | `unexpected character '` | `let x = "a"` |

A unit that can finish without returning gives `Main does not return on every path`. A missing or unnecessary capability gives one of these, with the line to change.

- `Load uses files`, with the missing line `uses files` as the correction
- `Main declares clock but calls nothing that uses it`, with the line to remove
- `only one call in a statement may use a capability, so that their order is clear`
- `do would ignore a possible failure, use do try to return it or let to check ok`

A `try` that has nothing to return gives one of these.

- `try needs else here, because Text has no ok and error to pass the failure on`
- `try needs else here, because MaybeInt has no ok and error to pass on`
- `try needs a record with an ok or present field, got Int`

When an `end` is missing, the message names the block whose indentation does not match, so keep the indentation consistent.

Some mistakes only appear while the program runs. It then prints a message on standard error and exits with status 1. Messages in this table start with `nave:`, the file and the line.

| Expression | Message |
| --- | --- |
| `1 / 0` | `division by zero` |
| `[1, 2][5]` | `list index out of bounds` |
| `toInt(1e30)` | `Decimal outside Int range` |
| `size(toText(1.5, 200))` | `decimal places must be 0 to 100` |

Running out of stack prints `nave: stack overflow` on the direct Linux backend. When the output cannot be written, for example to a full disk, a program prints `nave: cannot write the output`. Invalid command-line arguments exit with status 2, as described in the [compiler guide](compiler.md#commands).

## Reserved names

`unit`, `record`, `out`, `end`, `let`, `var`, `set`, `if`, `else`, `try`, `fail`, `for`, `while`, `in`, `and`, `or`, `not`, `true`, `false`, `import`, `export`, `as`, `uses`, `Int`, `Decimal`, `Bool`, `Text`, `List`, `Map`, `size`, `append`, `splitText`, `joinText`, `toText`, `toInt` and `toJson`.
