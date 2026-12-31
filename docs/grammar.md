# Grammar

The current C++ frontend reads one statement per line. Blank lines and comments are ignored. Leading and trailing whitespace are ignored. The following is a compact description of the implemented grammar.

```text
program    := unit+
unit       := "unit" name NL input* output block "end" NL
input      := name ":" type NL
output     := "out" type NL
type       := "Int" | "Decimal" | "Bool"
block      := statement*
statement  := "let" name "=" expression NL
            | "=>" expression NL
            | "if" expression NL block "else" NL block "end" NL
expression := sum (comparison sum)?
sum        := product (("+" | "-") product)*
product    := primary ("*" primary)*
primary    := literal | name | call | "(" expression ")"
            | ("+" | "-" | "not") primary
call       := name "(" (expression ("," expression)*)? ")"
comparison := "==" | "!=" | "<" | "<=" | ">" | ">="
```

Names begin with a letter or underscore and continue with letters, digits or underscores. Keywords and type names cannot be used as names. Boolean literals are `true` and `false`. Numeric literals use base ten, with an optional decimal point or exponent for floating-point values.

Unary operators bind most tightly, followed by multiplication, addition and subtraction, then comparisons. Comparisons do not chain. Type checking additionally requires matching call arguments, Boolean conditions and a return compatible with the output type on every path.

This grammar describes syntax. The [language reference](language.md) describes scope and numeric behavior.
