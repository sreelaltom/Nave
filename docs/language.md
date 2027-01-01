# Language reference

Nave programs are UTF-8 text files, conventionally ending in `.nave`. A file contains units and optional record declarations. A unit declares its inputs and output before its body.

## Units and records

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

Calls and record constructors use positional arguments in declaration order. Declarations may refer to types or units declared later in the file. Record fields are read using `value.field`. Records cannot contain themselves, directly or through other records or lists.

## Types

| Type | Meaning |
| --- | --- |
| `Int` | Signed 64-bit integer on supported targets |
| `Decimal` | Binary64 floating point on supported targets |
| `Bool` | `true` or `false` |
| `Text` | UTF-8 text |
| `List[T]` | An ordered list of values of type `T` |
| Record name | A value with the declared typed fields |

Integer addition, subtraction, multiplication and negation wrap modulo 2^64. An `Int` is promoted to `Decimal` when a Decimal is expected or mixed with an Int. There is no implicit conversion from Decimal to Int. Decimal uses binary floating-point rounding, so values such as 0.1 are generally approximate. It is unsuitable for exact base-10 financial calculations. Decimal arithmetic may produce infinities or NaNs. NaN compares unequal to itself. Exact base-10 arithmetic remains a future feature.

Dividing two Ints with `/` truncates toward zero, and `%` gives the remainder with the sign of the left operand. Dividing by zero stops the program with a diagnostic. Dividing the minimum Int by -1 wraps. If either operand is a Decimal, `/` performs binary64 division, where dividing by zero gives an infinity or NaN. `%` accepts Int operands only.

`toInt(decimal)` truncates toward zero and stops the program when the result does not fit an Int. `toText(value)` converts an Int, Decimal, Bool or Text to the same text the program would print. `toText(number, places)` writes a fixed number of decimal places, from 0 to 100.

## Text

Text literals use double quotes. Supported escapes are `\"`, `\\`, `\n`, `\r` and `\t`. Text supports concatenation with `+` and equality or inequality with `==` and `!=`. Text equality compares UTF-8 bytes. `size(text)` counts Unicode code points in valid UTF-8, not grapheme clusters. Text cannot contain a null byte.

`splitText(text, separator)` returns a `List[Text]` with the pieces between separators, including empty pieces. An empty separator splits the text into code points.

## Lists and iteration

```nave
unit Sum
    values: List[Int]
    out Int
    var total = 0
    for value in values
        set total = total + value
    end
    => total
end

unit Main
    out Int
    let values = [10, 20, 30]
    => Sum(values) + values[0] + size(List[Int]())
end
```

List literals infer their element type. Use `List[Int]()` for an empty list or `List[Decimal](1, 2.5)` to specify the type. Lists may contain records or other lists. Numeric Int elements may be promoted to Decimal. Indexes start at zero. An out-of-range index stops the program with a diagnostic. `size(list)` returns the number of elements.

A `for` loop visits each element in order. The loop variable is local and immutable. Lists and record fields cannot be modified in place.

`append(list, value)` returns a list with one more element and leaves the original unchanged. Repeatedly appending to the newest list is efficient because lists share storage. Appending to an older list copies it.

`joinText(values, separator)` takes a `List[Text]` and a `Text` separator. It returns the joined text, with an empty result for an empty list. The runtime allocates the result once. The standard library exposes this operation as `std.text.Join` through a relative module import.

## Local values and decisions

`let` binds an immutable local value. `var` binds a mutable local value, and `set` assigns to it without changing its type. A binding cannot be redeclared in its scope. Bindings introduced inside a branch or loop do not escape it.

`if` requires a Bool condition. Add `else if` branches and an `else` block as needed. One `end` closes the whole chain.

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
```

Each path through a unit must return with `=>`. An `if` without `else` may run no branch, so a return must follow it. A loop may execute zero times, so a return inside a loop alone does not satisfy this requirement.

## Expressions and source layout

Expressions support numeric and Boolean literals, Text and list literals, names, calls, field access, indexing, parentheses, unary `+`, `-` and `not`, arithmetic `+`, `-`, `*`, `/` and `%`, and comparisons `==`, `!=`, `<`, `<=`, `>` and `>=`. Use parentheses when negating a comparison, such as `not (a == b)`.

`and` and `or` combine Bool values. `and` binds more tightly than `or`, and both bind less tightly than comparisons. They evaluate the right side only when the left side does not decide the result, so `i < size(values) and values[i] == 0` is safe.

Only numeric values support ordering.

Each statement occupies one line. Indentation is for readability. A `#` outside a text literal starts a comment.

## Modules

Each file is a module. Put relative imports before declarations and give each import a local alias. Only declarations marked `export` can be referenced from another file.

```nave
import "pricing.nave" as pricing

unit Main
    out Decimal
    let item = pricing.Item("Tea", 2.5)
    => pricing.Total(item, 4)
end
```

The imported file can contain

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

Imports resolve relative to the file containing the import. Use `alias.Name` for exported units and types, including inside `List[alias.Type]`. Names without an export are private to their file. Import aliases cannot be reused as local bindings. A file can import another file through multiple paths, but import cycles are rejected.
