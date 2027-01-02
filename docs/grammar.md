# Grammar

The C++ frontend reads one statement per line. Blank lines and comments are ignored. This is a compact description of the implemented syntax.

```text
program    := (record | unit | test)+
record     := "record" name NL field+ "end" NL
field      := name ":" type NL
unit       := "unit" name NL input* uses? output (block | external) "end" NL
input      := name ":" type NL
uses       := "uses" ("nothing" | capability ("," capability)*) NL
capability := "console" | "files" | "network" | "clock" | "native"
output     := "out" type NL
test       := "test" text NL (statement | expression NL)+ "end" NL
external   := "from" '"nave"' "call" name NL
            | "from" '"' library '"' "call" kind name NL
kind       := "int" | "unsigned" | "long" | "double" | "text" | "void"
type       := "Int" | "Decimal" | "Bool" | "Text" | record-name | letter
            | "List[" type "]" | "Map[" ("Int" | "Text") "," type "]"
block      := statement*
statement  := ("let" | "var" | "set") name "=" (expression | attempt) NL
            | "=>" answer NL
            | "do" (expression | attempt) NL
            | "if" expression NL block
              ("else if" expression NL block)* ("else" NL block)? "end" NL
            | "for" name "in" expression NL block "end" NL
            | "while" expression NL block "end" NL
attempt    := "try" expression ("else" answer)?
answer     := "fail"? expression
expression := conjunction ("or" conjunction)*
conjunction := comparison ("and" comparison)*
comparison := sum (comparator sum)?
sum        := product (("+" | "-") product)*
product    := primary (("*" | "/" | "%") primary)*
primary    := ("+" | "-" | "not") primary | atom postfix*
atom       := literal | name | call | list | "(" expression ")"
call       := name "(" (expression ("," expression)*)? ")"
            | name "(" (expression ",")* argument ("," argument)* ")"
argument   := name ":" expression
list       := "[" (expression ("," expression)*)? "]"
            | type-list "(" (expression ("," expression)*)? ")"
            | type-map "(" (entry ("," entry)*)? ")"
entry      := expression ":" expression
postfix    := "." name | "[" expression "]"
comparator := "==" | "!=" | "<" | "<=" | ">" | ">="
```

Names begin with a letter or underscore and continue with letters, digits or underscores. Keywords, type names and the built-in operations `size`, `joinText`, `splitText`, `append`, `toText`, `toInt` and `toJson` are reserved. `put`, `get`, `has`, `remove` and `keys` call the operations on maps unless the file declares a unit with that name. Numeric literals use base ten, with an optional decimal point or exponent for floating-point values. Text literals use double quotes and the escapes described in the language reference.

A `letter` is one capital letter. It is a type only in a unit whose inputs mention it, and stands for the type that each call gives. See [Generic units](language.md#generic-units).

Unary operators bind most tightly, followed by multiplication, division and remainder, then addition and subtraction, comparisons, `and`, and finally `or`. Comparisons do not chain. The type checker also validates names, field access, assignments, call arguments, indexing and return paths.

The second form of `call` names inputs or fields. Those without a name come first and fill the first positions. When the only expression before the names has the type of the record that is called, the call copies that record with changes. When it is a row of a database, the call reads the other fields from its columns. Of the built-in operations, only `toJson` accepts names, and then it needs them for all values.

In `type-list` and `type-map`, the type is a List or Map type. An empty `[]` and a list of different types are only valid where the type of the list is known.

An `attempt` returns from the unit when its first expression is a failure. That expression must have a record type with an `ok` or `present` field of type Bool. After `fail`, the expression is the message of a failure. See [Failures](language.md#failures).

`uses nothing` is for external units only, which always need a `uses` line. `library` is a file name such as `libm.so.6`. See [Capabilities](language.md#capabilities) and [Interoperability](interoperability.md).

Type annotations use the compact spelling `List[Int]`. See the [language reference](language.md) for behavior.

## Module syntax

```text
module     := import* (record | unit | test)*
import     := "import" '"' relative-path '"' "as" name NL
declaration := ["export"] (record | unit)
qualified  := name "." name
type       := ... | qualified | "List[" type "]" | "Map[" ("Int" | "Text") "," type "]"
```

A qualified name identifies an exported declaration in an imported file. Imports must precede declarations. The compiler resolves paths relative to the importing file. A path that starts with `std/` and leads to no file there is resolved in the library of the compiler.
