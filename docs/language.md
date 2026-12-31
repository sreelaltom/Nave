# Language reference

Nave programs are UTF-8 text files, conventionally ending in `.nave`. A file contains one or more units. Each unit declares its inputs and output before its body.

## Units and calls

```nave
unit Total
    price: Decimal
    quantity: Int
    out Decimal

    => price * quantity
end

unit Main
    out Decimal
    => Total(19.5, 3)
end
```

Input names and types appear in call order. Calls use positional arguments. A unit can call a unit declared later in the file, including itself. The default entry is `Main`. An entry with inputs receives command-line arguments in declaration order.

## Types

| Type | Meaning |
| --- | --- |
| `Int` | Signed 64-bit integer on supported targets |
| `Decimal` | Binary double-precision floating point |
| `Bool` | `true` or `false` |

An `Int` can be passed where a `Decimal` is expected. The reverse conversion is not implicit. Integer addition, subtraction and multiplication wrap at 64 bits on the supported backends. The positive part of an integer literal must fit in signed 64 bits. Decimal values are not exact decimal arithmetic and are unsuitable for exact financial calculations.

## Local values and decisions

```nave
unit Shipping
    distance: Int
    out Int

    if distance <= 10
        let cost = 5
        => cost
    else
        => 12
    end
end

unit Main
    out Int
    => Shipping(8)
end
```

`let` creates a local binding whose type is inferred from its expression. A binding cannot be redeclared in its scope. Bindings introduced inside a branch do not escape that branch. Each `if` requires an `else` and a `Bool` condition. Every path through a unit must return with `=>`. Statements after an unconditional return are rejected.

## Expressions

Supported expressions include numeric and Boolean literals, names, calls, parentheses, unary `+`, `-` and `not`, arithmetic `+`, `-` and `*`, and comparisons `==`, `!=`, `<`, `<=`, `>` and `>=`. Booleans support equality and inequality comparisons. Use parentheses around a comparison when negating it, as in `not (a == b)`.

Each statement occupies one line. Indentation is for readability. A `#` starts a comment extending to the end of the line.

Text, lists, records, imports and external operations are planned. They are not supported by the current compiler.
