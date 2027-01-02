Write ten programs in the language Nave, one file each: p1.nave to p10.nave in this folder.
This is all you know about Nave. There is no compiler here. Where you do not know how
something is written, write what seems most natural.

```nave
import "std/math.nave" as math

record User
    name: Text
    age: Int
end

unit Describe
    user: User
    out Text
    if user.age >= 18 and user.name != ""
        => "adult"
    end
    => "minor"
end

unit Main
    out Text
    let users = [User("Ann", 31), User("Bo", 9)]
    var oldest = 0
    for user in users
        set oldest = math.MaxInt(oldest, user.age)
    end
    => Describe(users[0]) + " " + toText(oldest)
end
```

Each program has a unit Main that returns the Text that is given. It must compute it from
the data, with the units and records that are named, and not write it down.

1. Record Employee(name, department, salary) with whole salaries. The average salary of each department as a decimal number: Ann IT 50, Bo IT 75, Cy HR 40. Text: `IT 62.5, HR 40`
2. Check whether brackets are balanced, with a unit Balanced that goes through the characters of a text. For "(a(b)c)" and "(a))(". Text: `true false`
3. Run-length encoding of "aaabccdd". Text: `a3b1c2d2`
4. Records Point(x, y) and Line(from, to) with decimal numbers. The length of the line from (0, 0) to (3, 4), and its middle. Text: `5 at 1.5,2`
5. The temperatures 20, 22, 19, 25 in Celsius as Fahrenheit (times 1.8 plus 32), rounded to whole numbers, and the highest of these. Text: `68 72 66 77 max 77`
6. Inventory as a map from name to count: start with pen 10, book 4. Apply the changes pen -3, book -5, lamp +2. A change that would go below 0 is refused. Text: `pen 7, book 4, lamp 2, refused 1`
7. Record Book(title, year, tags) where tags is a list of texts. The titles of all books with the tag "old", sorted by title. Data: Zebra 1900 old, Atlas 1950 old and map, Modern 2020 new. Text: `Atlas, Zebra`
8. Merge the sorted lists 1, 4, 9 and 2, 3, 10 into one sorted list with a unit Merge. Text: `1 2 3 4 9 10`
9. Turn "the quick brown fox" into the first letters of its words and the longest word. Text: `tqbf quick`
10. A unit Power by recursion, and the sum of the digits of 2 to the power 15. Text: `32768 26`
