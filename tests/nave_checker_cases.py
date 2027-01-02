"""Statements and programs with mistakes in names and types, for tests/nave_checker.py."""

TEMPLATE = '''import "std/core.nave" as core
import "std/collections.nave" as items
import "std/sqlite.nave" as sqlite
import "std/io.nave" as io
import "std/fs.nave" as fs
import "std/text.nave" as text

record Item
    name: Text
    price: Decimal
end

record Size
    width: Int
    height: Int
end

record Tree
    value: Int
    children: List[Tree]
end

record Row
    id: Int
    name: Text
    note: core.MaybeText
end

record Nested
    id: Int
    item: Item
end

record ResultItem
    ok: Bool
    value: Item
    error: Text
end

record Outcome
    ok: Bool
    code: Int
    error: Text
    item: Item
end

record Saved
    ok: Bool
end

record Failing
    ok: Bool
    error: Text
end

unit First
    values: List[T]
    out T
    => values[0]
end

unit Pair
    a: T
    b: T
    out List[T]
    => [a, b]
end

unit Looked
    values: Map[Text, V]
    key: Text
    out V
    => values[key]
end

unit Add
    a: Int
    b: Int
    out Int
    => a + b
end

unit Half
    value: Decimal
    out Decimal
    => value / 2
end

unit Given
    unitless: Text
    kind: Text
    count: Int
    out Text
    => unitless + kind + toText(count)
end

unit Save
    path: Text
    uses files
    out Saved
    let found = fs.Exists(path)
    => Saved(found)
end

unit Ok
    out ResultItem
    => Item("a", 1)
end

unit Statement
    number: Int
    price: Decimal
    yes: Bool
    word: Text
    numbers: List[Int]
    words: List[Text]
    scores: Map[Text, Int]
    places: Map[Int, Decimal]
    item: Item
    tree: Tree
    size_of: Size
    maybe: core.MaybeInt
    result: core.ResultInt
    rows: List[sqlite.Row]
    database: sqlite.Database
    uses files
    out ResultItem
    let fixed = 1
    var total = 0
    var sum = 0.0
    var list = List[Int]()
    var map = Map[Text, Int]()
    let height = 2
    let width = 3
    let kept = fs.Exists(word)
    STATEMENT
    => Item(word, price)
end

unit Main
    out Int
    => 1
end
'''

STATEMENTS = r'''let x = nmae
let x = nubmer
let x = missing
let x = Missing(1)\nlet y = Missing(1)
let x = missing\nlet y = missing
let x = null
let x = len(words)
let x = str(5)
let x = toString(5)
let x = range(5)
let x = toDecimal(5)
let x = Decimal(5)
let x = abs(5)
let x = trim(word)
let x = Trim(word)
let x = Sha256(word)
let x = ParseInt(word)
let x = Concat([1], [2])
let x = Contains([1], 2)
let x = Ad(1, 2)
let x = frist([1])
let x = sorted(numbers)
let x = print
let x = println("a")
let x = True
let x = False
let x = None
let x = if
let x = json.Parse("a")
let x = json.thing
let x = math.pi
let x = nothing.pi
let x = nubmer.pi
let x = self.total
let x = text.Trom(word)
let x = Main(a: 1)
let x = Main(1)
let x = Add(1)
let x = Add(1, 2, 3)
let x = Add(a: 1)
let x = Add(1, c: 2)
let x = Add(a: 1, a: 2)
let x = Add(1, a: 2)
let x = Add(a: 1, 2)
let x = Add(b: 1, a: 2)
let x = Add("a", 2)
let x = Add(1.5, 2)
let x = Add(b, a)
let x = Half(1)
let x = Half("a")
let x = Size(height, width)
let x = Size((height), (width))
let x = Size(size_of.height, size_of.width)
let x = Size(height, height)
let x = Given(word, number, kind)
let kind = "a"\nlet unitless = "b"\nlet count = 1\nlet x = Given(kind, unitless, count)
let x = Item("a")
let x = Item("a", "b")
let x = Item(1, 2)
let x = Item(name: "a")
let x = Item(name: "a", cost: 2)
let x = Item(item, price: 5)
let x = Item(item, price: "a")
let x = Item(item, cost: 5)
let x = Item(item, price: 1, price: 2)
let x = Item(item)
let x = Item(number, price: 1)
let x = Item(price: 1, item)
let x = Tree(1, [])
let x = Tree(1, [tree])
let x = Tree(1, [tree, 1])
let x = Tree(1, [1])
let x = item.nmae
let x = item.size
let x = item.cost.more
let x = word.size
let x = words.length
let x = scores.count
let x = scores.get("a")
let x = word.trim()
let x = number.toText()
let x = numbers.append(1)
let x = tree.children[0].value.more
let x = "Total: " + 5
let x = 5 + "a"
let x = word + yes
let x = numbers + 1
let x = numbers + [1]
let x = numbers + numbers
let x = word - word
let x = yes + yes
let x = item + item
let x = 1 - "a"
let x = 1 * "a"
let x = word / 2
let x = 1.5 % 2
let x = 7 // 2
let x = 7.5 // 2
let x = word // 2
let x = missing // 2
let x = "a" < 2
let x = 1 == yes
let x = yes < yes
let x = yes == yes
let x = item == item
let x = numbers == numbers
let x = [1] == 1
let x = 1 < 2 < 3
let x = 1 == 2 == 3
let x = 1 and yes
let x = yes or "a"
let x = yes and number == 1 or word
let x = not 1
let x = not number == 1
let x = -word
let x = -yes
let x = +price
let x = -9223372036854775808
let x = 9223372036854775808
let x = size(5)
let x = size(item)
let x = size()
let x = size(word, 1)
let x = toText(item)
let x = toText(1, 2, 3)
let x = toText(1, "a")
let x = toText(word, 2)
let x = toText(1, 2)
let x = toText()
let x = toInt(1)
let x = toInt(word)
let x = toInt(1.5, 2)
let x = toInt()
let x = splitText(word)
let x = splitText(1, "a")
let x = joinText(numbers, ",")
let x = joinText(words)
let x = joinText(words, 1)
let x = append(number, 1)
let x = append(numbers, "a")
let x = append(numbers, 1.5)
let x = append(numbers)
let x = append([], 1)
let x = append([1.5], 1)
let x = append([[1]], [])
let x = put(scores, 1, 2)
let x = put(scores, "a", "b")
let x = put(places, 1, 2)
let x = put(scores, "a")
let x = put(numbers, 1, 2)
let x = put()
let x = get(scores, "a")
let x = get(scores, "a", "b")
let x = get(scores, 1, 2)
let x = get(places, 1, 2)
let x = has(scores, 1)
let x = has(numbers, 1)
let x = has(scores)
let x = remove(places, "a")
let x = keys(numbers)
let x = keys(scores, 1)
let x = scores[1]
let x = places["a"]
let x = scores["a"]["b"]
let x = numbers["a"]
let x = numbers[1.5]
let x = word[0]
let x = number[0]
let x = numbers[0:1]
let x = numbers[missing]
let x = [1, "a"]
let x = [1, 2.5]
let x = [2.5, 1]
let x = [item, 1]
let x = []
let x = [[]]
let x = [[], [1]]
let x = [[1], [2.5]]
let x = [[1], [2]]
let x = [1, 2.5, "a", yes]
let x = List[Int](1, 2.5)
let x = List[Int]("a")
let x = List[Decimal](1, 2)
let x = List[List[Int]]([], [1])
let x = List[List[Decimal]]([1], [2.5])
let x = List[List[Int]](numbers)
let x = List[Missing]()
let x = List[Map[Missing, Int]]()
let x = List[Itme]()
let x = Map[Text, Missing]()
let x = Map[Item, Int]()
let x = Map[Missing, Int]()
let x = Map[Decimal, Int]()
let x = Map[Text, Int]("a": 1, "b": "c")
let x = Map[Text, Int](1: 1)
let x = Map[Text, Decimal]("a": 1)
let x = Map[Text, List[Int]]("a": [])
let x = Map[Text, Int]("a")
let x = Map[Text]()
let x = List[Int]
let x = List
let x = Map()
let x = First([])
let x = First(1)
let x = First()
let x = First([1, 2.5])
let x = First(numbers) + First(words)
let x = First(value: numbers)
let x = First(numbers, 1)
let x = Pair(1, 2.5)
let x = Pair(1, "a")
let x = Pair(2.5, 1)
let x = Pair([], [1])
let x = Pair([1], [])
let x = Pair(a: 1)
let x = Looked(scores, 1)
let x = Looked(places, "a")
let x = Looked(Map[Text, Item](), "a").name.more
let x = items.Contains([item], item)
let x = items.Contains([1], "a")
let x = items.Contains([1])
let x = items.Reverse([])
let x = items.ContainsInt([1], 2)
let x = items.SortBy([item], [item])
let x = items.Sort([1])
let x = toJson(1, 2)
let x = toJson()
let x = toJson([])
let x = toJson([[], [1]])
let x = toJson(a: 1, a: 2)
let x = toJson(a: 1, 2)
let x = toJson(a: [])
let x = toJson(a: item, b: scores, c: tree)
let x = toJson(tree) + toJson(maybe)
let fixed = 2
let word = 2
let total = 2
var x = 1\nlet x = 2
let x = missing\nlet x = 2
let x = missing\nlet y = x + 1\nlet z = y
var x = missing\nset x = 1
set unknown = 1
set fixed = 2
set number = 2
set total = 1.5
set total = "a"
set sum = 1
set sum = "a"
set list = [1]
set list = []
set list = ["a"]
set list = list + [1]
set list = list + list
set list = append(list, "a")
set map = {}
set map = put(map, "a", "b")
set map["a"] = 1
set total = total + missing
set total = try Ok()
set total = try text.ParseInt(word)
set item.price = 1
let x = []\nset x = append(x, 1)
let x = []\nset x = append(x, missing)
var x = []\nset x = append(x, missing)
var x = []\nset x = append(x, 1)\nlet y = size(x)
var x = []\nset x = x + [1]
var x = []\nset x = x + [missing]
var x = {}\nset x = put(x, "a", 1)
var x = {}\nset x = put(x, missing, 1)
var x = {}\nset x = put(x, "a", missing)
var x = {}\nset x = put(x, "a")
var x = {}\nset x = put(x, "a", 1
var x = {}\nset x["a"] = missing\nlet y = missing
var x = {}\nset x[missing] = 1\nlet y = missing
var x = Map()\nset x["a"] = 1
var x = []\nset x = append(x)
let x = [1, 2
let x = (1 + )
let x = missing + )
let x = "a" * 2 + )
let x = Add(1, missing, )
let x = Missing(1, )
let x = List[Missing](1, )
let x = Map[Missing
let x = word[0
let x = 1 = 2
let x = number = 1
let x = number in numbers
let x = missing in numbers
let x = number not in numbers
let x = number in scores
let x = yes && yes
let x = missing ? 1 : 2
if number\nlet x = 1\nend
if word\nlet x = missing\nend
if numbers\nend
if missing\nlet x = missing\nend
if 1 == 1\n=> 1\nelse\n=> 2\nend
if yes\n=> item\nelse\n=> item\nend
if yes\n=> missing\nelse\n=> missing\nend
if yes\nlet x = 1\nend\nlet y = x
if yes\nlet x = 1\nend\nlet x = 2
while number\nend
while true\nset total = total + 1\nend
while (true)\nset total = total + 1\nend
while true\n=> item\nend
for x in number\nlet y = x + 1\nend
for x in word\nend
for x in scores\nend
for x in numbers\nset x = 1\nend
for x in numbers\nset total = total + x\nend\nlet y = x
for number in numbers\nlet y = number\nend
for x in [1, 2.5]\nset total = x\nend
for x in []\nend
for x in [[1], []]\nend
for x in missing\nlet y = x.more\nset x = 1\nend
for x in numbers\nlet y = x\nend\nfor x in words\nlet y = x + 1\nend
=> 1
=> item
=> "text"
=> ResultItem(yes, item, word)
=> ResultItem(yes, item)
=> fail "no"
=> fail 1
=> fail missing
=> fail "a" + 1
=> fail
=> Ok()
=> result
=> missing
=> []
=> item\nlet x = 1
=> item\nlet x = missing
=> try Ok()
do 1 + 2
do Ok()
do Save(word)
do io.WriteLine("a")
do io.WriteLine("a")\ndo io.WriteLine("b")
do fs.Exists(word)
do fs.Read(word)
do try fs.Read(word)
do try fs.Exists(word)
do try Save(word)
do try Ok()
do missing
let x = fs.Exists(word) and fs.Exists(word)
let x = fs.Exists(word) and missing
let x = fs.Exists(word, fs.Exists(word))
let x = io.WriteLine("a") and missing
let x = [fs.Exists(word), fs.Exists(word)]
let x = try Ok()\nlet y = x.price + x.name
let x = try result
let x = try maybe
let x = try maybe else 1
let x = try maybe else item
let x = try maybe else fail "none"
let x = try maybe else fail error
let x = try maybe else ResultItem(yes, item, word)
let x = try result else error
let x = try result else fail error
let x = try result else fail error + 1
let x = try result else fail "a" + error
let x = try result else missing
let x = try result else
let x = try result else 1
let x = try 1
let x = try item
let x = try missing
let x = try missing else missing
let x = try fs.Read(word)\nlet y = x + 1
let x = try fs.Read(word) else fs.Read(word)
let x = try Save(word)
let x = try Save(word) else fail "a"
let x = try Failing(yes, word)\nlet y = x.error
let x = try Failing(yes, word) else fail error
let x = try text.ParseInt(word) + 1
let x = 1 + try result
let x = try
let error = 1\nlet x = try result else fail error
let error = 1\nlet x = try result else fail "a"
let fixed = try result
let x = List[Row](rows)
let x = List[Item](rows)
let x = List[Nested](rows)
let x = List[Int](rows)
let x = List[Bool](rows)\nlet y = List[Decimal](rows)\nlet z = List[core.MaybeInt](rows)
let x = List[Map[Text, Int]](rows)
let x = List[List[Int]](rows)
let x = List[sqlite.Value](1, word, yes, price, maybe)
let x = List[sqlite.Value](1, item)
let x = List[sqlite.Value](item)
let x = Row(rows[0])
let x = Row(rows[0], id: 1)
let x = Row(rows[0], id: "a")
let x = Row(rows[0], ident: 1)
let x = Row(rows[0], id: 1, id: 2)
let x = Nested(rows[0])
let x = Nested(rows[0], item: item)
let x = Row(rows, id: 1)
let x = sqlite.Query(database, "a", [1, word])
let x = sqlite.Query(database, "a", [1, item])
let x = sqlite.Query(database, "a", 1)
let x = sqlite.Query(database, "a", [maybe, yes, 2.5])
let x = sqlite.Run(database, "a", append([1], word))
let x = sqlite.OfInt(word)
let x = append(List[sqlite.Value](), word)
let x = append(List[sqlite.Value](), item)
let x = Wrong
let x = text
let x = items.Reverse
let x = (((number)))
let x = (number).more
let x = (missing).more
let x = missing.more.most
let x = 1.5e400
let x = "\q"
let x = 99999999999999999999
let x = "\0"
let x = 1e
let x = 1x
let x = .
let x = price *. number
let x = not.Add(word)
let x = List[2.5]()
let x = List[Add(1).Item]()
let x = List[I"nt]()
let x = List[core.Missing, Int]()
let x = List[core.Missing and]()
let x = Map[Text,  Missing]()
let x = Map[Text,Int]("a": 1) + Map[ Text , core.MaybeInt ]()
let x = List[ List[core.MaybeInt] ](1, missing)
let x = List[List[Map[Text]]]() + List[core.Missing]()
let x = List[core.Missing]() + List[Int()
let x: Map[Text,  Int] = {}
Map[Text,  numbers: Text]
let x = List[core. MaybeInt]()
let x = List[core .MaybeInt]()
let x = Map[Text, Int ,Int]()
let x = é
let x = 2 ** 3
let x = (y) => y
let x = == 1
let x = 1 == = 2
let x = List[1]()
let x = List[]()
let x = Map[1, Int]()
let mut x = 1
let x: Int = 1
let x
let x + 1
let if = 1
for x, y in numbers
set total + = 1
set total + 1
set numbers[0] = 1
set item.1 = 1
item.price = 2
numbers[0] = 1
numbers[0] += 1
// comment
/* comment */
append numbers 1
total++
repeat
break
continue
elseif yes
}
fail "a"
import "a.nave" as a
uses files
from "nave" call range_int
if yes\nlet x = missing
for x in numbers\nlet x = missing
for x numbers\nlet x = missing\nend
let x = "a
let x = 'a'
let x = item.1
let x = item.
let x = x => x
let x = numbers.map(x => x + 1)
let x = try Saved(yes)
let x = try 5.5
let x = try size_of
let y = 1\nexport unit A
export let x = 1
if yes:\nlet x = missing\nend
if yes then\nlet x = missing\nend
while yes {\nlet x = missing\nend
else:
if yes\nlet x = 1\nelse\nlet x = 2\nelse\nlet x = missing\nend
if yes\nlet x = 1\nelse maybe\nlet x = missing\nend
let x = word == "a" and (number == 1 or missing)
print(word)
x = 1
return 1
number += 1
numbers.append(1)
const x = 1
loop\nlet x = missing\nend
elif yes'''.split("\n")
# An element of this list stands for lines where \n separates them.
STATEMENTS = [statement.replace("\\n", "\n") if '"\\q"' not in statement else statement for statement in STATEMENTS]
STATEMENTS += ["let x = " + "(" * 250 + "1" + ")" * 250, "let x = " + "List[" * 60 + "Int" + "]" * 60 + "()", "let x = " + "-" * 250 + "1",
               "\n".join(["if yes"] * 1010 + ["end"] * 1010), "let x = toJson(" + "[" * 60 + "1" + "]" * 60 + ")"]

TEST_LINES = r'''Add(1, 2) == 3
Add(1, 2) == "a"
Add(1, 2)
Add(1, 2) > 2 and true
1 == 1 and (2 == 2)
not (1 == 2)
not(1 == 2)
(1 == 2) == false
[1] == [1]
[1] == ["a"]
[1] == []
[] == [1]
[] == []
[1] < [2]
[1] == 1
[1, "a"] == [1]
missing == 1
1 == missing
1 ==
== 1
"a" < "b"
"a" + 1 == "b"
Item("a") == Item("a")
Item("a") == Item(1)
Item("a") != Item("b")
Item("a") == [1]
Map[Text, Int]() == Map[Text, Int]()
First([1]) == 1
First([1]) == "a"
Write(1)
Write(1) == Write(2)
Write(1) and Write(2)
let x = try Parse("1")\nx == 1
let x = try Parse("1") else 1\nx == 1
let x = 1\nset x = 2
let x = [1]\nx == [1, 2]
=> 1
if 1 == 1\n1 == 2\nend
for x in [1]\nx == 1\nx == "a"\nend
while true\n1 == 1\nend
a & b == c
1 == (2
1 = 1
true == false
missing
fail "a"
size("a") == 1 or size("b")
[1][0] == 1
Broken(1) == Broken(1)
toJson(a: 1) == "{}"
"and" == "or"
1 == 1.5
1.5 > 1'''.split("\n")

TEST_PROGRAM = '''import "std/io.nave" as io
record Item
    name: Text
end
record Broken
    name: Missing
end
record ResultInt
    ok: Bool
    value: Int
    error: Text
end
unit Parse
    value: Text
    out ResultInt
    => size(value)
end
unit Add
    a: Int
    b: Int
    out Int
    => a + b
end
unit First
    values: List[T]
    out T
    => values[0]
end
unit Write
    number: Int
    uses console
    out Bool
    => io.WriteLine(toText(number))
end
'''

PROGRAMS = ["# nothing\n", "", "record A\n    a: Int\nend\n"]
PROGRAMS += [TEST_PROGRAM.replace("Missing", "Int") + "test \"one\"\n" + "".join(f"    {part}\n" for part in line.split("\\n")) + "end\n" for line in TEST_LINES]
PROGRAMS.append(TEST_PROGRAM + "".join(f"test \"{number}\"\n" + "".join(f"    {part}\n" for part in line.split("\\n")) + "end\n" for number, line in enumerate(TEST_LINES)))
PROGRAMS.append("unit Main\n    a: " + "List[" * 60 + "Int" + "]" * 60 + "\n    out Int\n    => 1\nend\n")
PROGRAMS += [text.strip("\n") + "\n" for text in r'''
unit Main
    a: Missing
    b: Missing
    out Nothing
    => a
end
unit Other
    out Int
    => Main(1, 2)
end
====
unit Main
    a: int
    b: List[string]
    out str
    => a
end
record A
    a: List<int>
    b: Int[]
end
record B
    b: dict[str, int]
end
record C
    c: Int,
end
record D
    d: Itn
end
record E
    e: Int?
end
record F
    f: Map[Decimal, Int]
end
record G
    g: Map[List[Int], Int]
end
record H
    h: Map[Int, Map[Bool, int]]
end
====
record Main
    a: Main
end
record A
    b: B
end
record B
    c: C
    list: List[A]
end
record C
    a: A
end
record D
    a: A
end
record E
    d: List[D]
end
unit Use
    d: D
    e: E
    out Int
    let x = d.a
    let y = E([])
    let z = toJson(e)
    let w = e.d
    => toJson(w)
end
unit Make
    out D
    => D(1)
end
====
unit A
    out Int
end
unit B
    out Int
    if true
        => 1
    end
end
unit C
    out Int
    if true
        => 1
    else if false
        => 2
    end
end
unit D
    out Int
    while true
        let x = 1
    end
end
unit E
    out Int
    while true
        let x = 1
    end
    => 1
end
unit F
    out Int
    => 1
    => 2
end
unit G
    out Int
    => 1
    let x = missing
    => 2
end
unit H
    out Int
    if true
        => 1
    else
        => 2
    end
    => 3
end
unit I
    out Int
    if true
        => missing
    else
        => 2
    end
    => 3
end
====
import "std/io.nave" as io
import "std/fs.nave" as fs
import "std/time.nave" as time
unit A
    out Bool
    let a = io.WriteLine("a")
    let b = fs.Exists("a")
    let c = time.Now()
    => a
end
unit B
    uses clock
    out Bool
    let a = io.WriteLine("a")
    let b = fs.Exists("a")
    let c = time.Now()
    => a
end
unit C
    uses clock, files
    out Bool
    => fs.Exists("a")
end
unit D
    uses console, files, clock
    out Bool
    => io.WriteLine("a")
end
unit E
    value: T
    out T
    let a = io.WriteLine("a")
    => value
end
unit F
    value: T
    uses clock
    out T
    let a = io.WriteLine("a")
    => value
end
unit G
    value: T
    uses clock
    out T
    => value
end
unit H
    uses clock
    out Int
    let a = E(1)
    let b = E("a")
    let c = F(1)
    => G(1)
end
====
unit Largest
    values: List[T]
    out T
    var best = values[0]
    for value in values
        if value > best
            set best = value
        end
    end
    => best
end
unit Uncalled
    a: T
    b: K
    out K
    => a + b
end
unit Wider
    value: T
    out Int
    => Wider([value])
end
unit Two
    a: T
    b: K
    out Map[Text, K]
    let x = List[T](a)
    let y = List[K](b)
    let z = Map[T, K]()
    => Map[Text, K]("a": b)
end
unit Main
    out Int
    let a = Largest([true])
    let b = Largest(["a"])
    let c = Two(1, "a")
    let d = Two("a", 1)
    let e = Two([1], 1)
    => Wider(1)
end
====
import "std/collections.nave" as items
record Item
    name: Text
end
unit Main
    out Int
    let x = items.Contains([Item("x")], Item("x"))
    let y = items.Distinct([Item("x")])
    let z = items.IndexOf([[1]], [1])
    => 1
end
====
unit A
    a: T
    uses nothing
    out Int
    from "libm.so.6" call int abs
end
unit B
    a: Int
    uses files
    out Int
    from "nave" call range_int
end
unit C
    a: Int
    uses files
    out Int
    from "nave" call missing
end
unit D
    a: Text
    uses nothing
    out Int
    from "nave" call file_kind
end
unit E
    a: Text
    uses clock
    out Int
    from "nave" call file_kind
end
record Node
    a: Text
    b: Int
end
unit F
    a: Text
    uses nothing
    out List[Node]
    from "nave" call json_nodes
end
unit G
    a: List[Node]
    uses nothing
    out List[Int]
    from "nave" call json_places
end
unit H
    uses files
    out Int
    => D("a") + E("a")
end
====
unit A
    uses nothing, files
    out Int
    => 1
end
unit B
    uses native
    out Int
    from "nave" call splitText(range_int, "")
end
unit C
    uses native
    out Int
    from "nave" run range_int
end
unit D
    uses native
    out Int
    from "lib/m.so" call int abs
end
unit E
    uses native
    out Int
    from "libm.so" call integer abs
end
unit F
    uses native
    out Int
    from "libm.so" call double abs
end
unit G
    a: Int
    b: Int
    c: Int
    d: Int
    e: Int
    f: Int
    g: Int
    uses native
    out Int
    from "libm.so" call int abs
end
unit H
    a: List[Int]
    uses native
    out Int
    from "libm.so" call int abs
end
unit I
    uses files, files
    out Int
    => 1
end
unit J
    uses disk
    out Int
    => 1
end
unit K
    uses native
    out Int
    from "libm.so" call int 1abs
end
unit L
    a: Int
    a: Text
    List: Int
    out Int
    => 1
end
record A
    a: Int
end
record M
end
record N
    a: Int
    a: Int
    b
end
====
function Add(a: Int) -> Int
    => a
end
struct Item
    name: Text
end
class Other:
    name: Text
end
struct Third name
unit Nothing
    uses nothing
    out Int
    => 1
end
test "a
    1 == 1
end
test "open"
    if true
        1 == 1
    for x in [1]
        1 == 1
    end
end
test "no lines"
end
test "else"
    1 == 1
else
    1 == 2
end
====
import "std/text.nave" as Trim
import "std/text.nave" as text
import "std/text.nave" as text
import "std/text.nave
import "/std/text.nave" as other
import "std/missing.nave" as missing
import "std" as std
import std.text
unit Trim
    out Text
    => Trim.Trim(" a") + text.(1) + missing.Trim("a")
end
unit text
    out Text
    => text.Trim("a") + __nave_m9_Trim("a")
end
unit missing.Trim
    out Int
    => 1
end
unit text.Trim
    out Int
    => 1
end
unit fs.Trim
    out Int
    => 1
end
====
unit keys
    a: Int
    out Int
    => a
end
unit get
    a: Text
    put: Int
    out Int
    => put
end
unit Main
    out Text
    let m = Map[Text, Int]("a": 1)
    let a = get(m, "a", 1)
    let b = put(m, "a", 1)
    let c = get(put: 1, a: "a")
    => toJson(m)
end
====
record Error
    error: Int
    ok: Bool
end
record Long
    ok: Bool
    value: Bool
    error: Text
end
record Four
    ok: Bool
    value: Int
    error: Text
    more: List[Int]
end
unit A
    out Error
    => fail "a"
end
unit B
    out Long
    => true
end
unit C
    out Four
    let x = try B()
    => 1
end
unit D
    out Long
    let x = try C()
    let y = try A()
    => x == 1
end
unit E
    out Long
    let x = try C() else true
    => fail "a"
end
====
record A
    a: Missing
    b: Int
end
record ResultA
    ok: Bool
    value: A
    error: Text
end
unit M
    a: A
    out Int
    let x = a.b
    let y = A(1, 2)
    let z = toJson(a)
    => a.a
end
unit N
    out ResultA
    let x = try N()
    => fail "a"
end
unit O
    out ResultA
    => A(1, 2)
end
unit P
    out Int
    => M(A(1, 2)) + missing
end
'''.split("====\n")]
