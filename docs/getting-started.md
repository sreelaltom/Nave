# Getting started

This guide takes you from building the compiler to a small program with records, lists and several files. It assumes you have programmed before, in any language.

Every program on this page is compiled and run by the test suite, and its output is checked.

## Install

You need Git, a C++17 compiler and Make. On Ubuntu and Debian, install them and get the source with

```sh
sudo apt install git g++ make
git clone https://github.com/sreelaltom/Nave.git
cd Nave
```

On macOS, `xcode-select --install` provides all three. Nave is developed and tested on Linux with x86-64 processors. macOS uses the [C backend](compiler.md#backends) and has not been tested.

From the repository root, run

```sh
make
export PATH="$PWD/build:$PATH"
nave --help
```

The last line prints the commands. `export` only holds for the terminal in which you typed it.

To install Nave for all users instead, run `sudo make install`. It copies the compiler to `/usr/local/bin` and the standard library to `/usr/local/lib/nave`. `PREFIX` chooses another place, as in `make install PREFIX="$HOME/.local"`.

You can save the programs below in any folder. Imports such as `"std/text.nave"` find the library that came with the compiler. Any text editor works, and there is no editor plugin yet.

If a step fails, see [Help](help.md#installing). To get a newer version later, run `git pull` and `make` again.

## First program

Save this as `hello.nave`.

```nave
unit Main
    out Text
    => "Hello, world"
end
```

Run it with `nave run hello.nave`.

```output
Hello, world
```

A program is made of units, which are like functions. `out` gives the type of the result and `=>` returns it. The program starts at `Main` and prints what `Main` returns.

## Inputs

Inputs come first in a unit, one on each line with a type.

```nave
unit Area
    width: Int
    height: Int
    out Int
    => width * height
end

unit Main
    out Text
    => "The area is " + toText(Area(3, 4))
end
```

```output
The area is 12
```

`+` joins two Texts, so the number is converted with `toText` first.

When `Main` has inputs, they come from the command line. With this program saved as `greet.nave`, `nave run greet.nave Alex 3` passes two arguments.

```nave args="Alex 3"
unit Main
    name: Text
    visits: Int
    out Text
    => name + " has visited " + toText(visits) + " times"
end
```

```output
Alex has visited 3 times
```

## Names that hold values

`let` names a value that never changes. `var` names one that `set` can change. The type is inferred from the value.

```nave
unit Main
    out Decimal
    let price = 2.5
    var total = price * 4
    set total = total - 1
    => total
end
```

```output
9
```

## Decisions

```nave
unit Describe
    degrees: Int
    out Text
    if degrees < 0 or degrees > 40
        => "extreme"
    else if degrees < 15
        => "cool"
    end
    => "warm"
end

unit Main
    out List[Text]
    => [Describe(-3), Describe(10), Describe(22)]
end
```

```output
[extreme, cool, warm]
```

One `end` closes the whole chain. Every path through a unit must return a value, and the compiler tells you when one does not.

## Lists and loops

```nave
unit Main
    out List[Int]
    var squares = List[Int]()
    for n in [1, 2, 3, 4]
        set squares = append(squares, n * n)
    end
    => squares
end
```

```output
[1, 4, 9, 16]
```

`append` returns a new list, so assign the result. An empty list needs its type, as in `List[Int]()`, unless it is an argument or a field. To count without writing the numbers out, use `RangeInt` from the collections library.

```nave
import "std/collections.nave" as items

unit Main
    out Int
    var total = 0
    for n in items.RangeInt(1, 101)
        set total = total + n
    end
    => total
end
```

```output
5050
```

`while` repeats as long as a condition holds.

```nave
unit Main
    out Int
    var power = 1
    while power < 1000
        set power = power * 2
    end
    => power
end
```

```output
1024
```

## Tests

Write what must be true in a `test`, beside the units.

```nave
unit Tax
    price: Int
    out Int
    => price / 5
end

test "tax"
    Tax(100) == 20
    Tax(0) == 0
end

unit Main
    out Int
    => 100 + Tax(100)
end
```

```output
120
```

`nave test main.nave` prints `OK, 1 test`, or the line that is not true and the value it found.

## Maps

A map finds a value by its key. Write the types of the keys and the values. Keys are `Text` or `Int`.

```nave
unit Main
    out Text
    var stock = Map[Text, Int]("tea": 5, "jam": 2)
    set stock = put(stock, "tea", stock["tea"] - 1)
    set stock = put(stock, "rice", 8)
    => toJson(stock) + " " + toText(get(stock, "salt", 0))
end
```

```output
{"tea":4,"jam":2,"rice":8} 0
```

`stock["salt"]` would stop the program, because there is no such key. `get` gives its last input instead. Use `keys(stock)` to go through a map. The [language reference](language.md#maps) lists all operations.

## Records

A record groups named fields. Create one by giving its fields in order, or by name.

```nave
import "std/text.nave" as text

record Book
    title: Text
    pages: Int
end

unit Longest
    books: List[Book]
    out Book
    var best = books[0]
    for book in books
        if book.pages > best.pages
            set best = book
        end
    end
    => best
end

unit Main
    out Text
    let books = [Book("Dune", 612), Book("Emma", 474)]
    let book = Longest(books)
    => text.Format("{} has {} pages", [book.title, toText(book.pages)])
end
```

```output
Dune has 612 pages
```

Records do not change after they are created. To change a field, copy the record and name what differs.

```nave
record Book
    title: Text
    pages: Int
    read: Bool
end

unit Finish
    book: Book
    out Book
    => Book(book, read: true)
end

unit Main
    out Book
    => Finish(Book(title: "Emma", pages: 474, read: false))
end
```

```output
{title: Emma, pages: 474, read: true}
```

## Several files

Put shared code in its own file and mark what others may use with `export`. The repository contains this example in `examples/modules`. The file `pricing.nave` holds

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

Another file imports it with a path relative to itself and a short name.

```nave
import "pricing.nave" as pricing

unit Main
    out Decimal
    let item = pricing.Item("Tea", 2.5)
    => pricing.Total(item, 4)
end
```

```output
10
```

## Reading input and files

A unit that reaches outside the program lists what it uses between its inputs and `out`. This program asks for a name and keeps a list of visitors in a file.

```nave
import "std/fs.nave" as fs
import "std/io.nave" as io

unit Main
    uses console, files
    out Text
    do io.WriteLine("What is your name?")
    let name = try io.ReadLine() else "Nobody there"
    do try fs.Append("visitors.txt", name + "\n") else error
    => "Welcome, " + name
end
```

`do` runs a call for its effect. Operations that can fail return a record with `ok`, `value` and `error`. `try` takes the `value`, or returns what follows `else` when the operation failed. In that part, `error` is the message. See [Failures](language.md#failures). The compiler tells you when a unit needs a `uses` line or when one is no longer needed.

The [standard library](standard-library.md) also covers dates, JSON and exact amounts of money.

## Check, run and build

```sh
nave check hello.nave
nave run hello.nave
nave build hello.nave -o hello
./hello
```

`check` only looks for mistakes. `build` writes a program you can run without Nave. On Linux x86-64, Nave creates it directly. Elsewhere it uses a C compiler.

When something is wrong, the message gives the file and line, such as `hello.nave:3: unknown value nmae`. One check shows all mistakes it can find. The [language reference](language.md#error-messages) explains common messages.

## What Nave cannot do yet

Programs cannot open windows or start other programs, unless they call a C library through an [external unit](interoperability.md). [Units can be generic](language.md#generic-units), but records cannot. Records, lists and maps cannot be compared with `==`. The [roadmap](../README.md#development-roadmap) lists what is planned.

## Next steps

- [Build a backend](backend.md) continues with a server, a database and logins.
- [Help](help.md) compares Nave with languages you may know.
- The [language reference](language.md) describes every feature.
- The [standard library](standard-library.md) lists every unit with an example.
- The [HTTP library](standard-library.md#http) shows how to write a server, and [examples/backend](../examples/backend) is a complete one with a database.
- The [examples](../examples) directory has more complete programs.
