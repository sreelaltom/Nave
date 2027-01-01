# Grammar

The C++ frontend reads one statement per line. Blank lines and comments are ignored. This is a compact description of the implemented syntax.

```text
program    := (record | unit)+
record     := "record" name NL field+ "end" NL
field      := name ":" type NL
unit       := "unit" name NL input* output block "end" NL
input      := name ":" type NL
output     := "out" type NL
type       := "Int" | "Decimal" | "Bool" | "Text" | record-name
            | "List[" type "]"
block      := statement*
statement  := ("let" | "var" | "set") name "=" expression NL
            | "=>" expression NL
            | "if" expression NL block
              ("else if" expression NL block)* ("else" NL block)? "end" NL
            | "for" name "in" expression NL block "end" NL
expression := conjunction ("or" conjunction)*
conjunction := comparison ("and" comparison)*
comparison := sum (comparator sum)?
sum        := product (("+" | "-") product)*
product    := primary (("*" | "/" | "%") primary)*
primary    := ("+" | "-" | "not") primary | atom postfix*
atom       := literal | name | call | list | "(" expression ")"
call       := name "(" (expression ("," expression)*)? ")"
            | name "(" argument ("," argument)* ")"
            | record-name "(" expression ("," argument)+ ")"
argument   := name ":" expression
list       := "[" expression ("," expression)* "]"
            | type-list "(" (expression ("," expression)*)? ")"
postfix    := "." name | "[" expression "]"
comparator := "==" | "!=" | "<" | "<=" | ">" | ">="
```

Names begin with a letter or underscore and continue with letters, digits or underscores. Keywords, type names and the built-in operations `size`, `joinText`, `splitText`, `append`, `toText` and `toInt` are reserved. Numeric literals use base ten, with an optional decimal point or exponent for floating-point values. Text literals use double quotes and the escapes described in the language reference.

Unary operators bind most tightly, followed by multiplication, division and remainder, then addition and subtraction, comparisons, `and`, and finally `or`. Comparisons do not chain. The type checker also validates names, field access, assignments, call arguments, indexing and return paths.

The second form of `call` names every input or field. The third copies a record with changes, so its first expression must have that record type. Built-in operations accept the first form only.

Type annotations use the compact spelling `List[Int]`. See the [language reference](language.md) for behavior.

## Module syntax

```text
module     := import* (record | unit)*
import     := "import" '"' relative-path '"' "as" name NL
declaration := ["export"] (record | unit)
qualified  := name "." name
type       := ... | qualified | "List[" type "]"
```

A qualified name identifies an exported declaration in an imported file. Imports must precede declarations. The compiler resolves paths relative to the importing file.
