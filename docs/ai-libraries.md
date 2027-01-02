# Input, files, time and data for AI models

Read this after the [AI guide](ai-guide.md) when a program needs these libraries.

```nave
import "../std/fs.nave" as fs
import "../std/io.nave" as io
import "../std/json.nave" as json

# Every unit on the way to an effect needs the uses line.
unit Name
    path: Text
    uses files
    out Text
    let content = try fs.Read(path) else error
    let document = try json.Parse(content) else error
    let name = try json.TextAt(document, "user.name") else "no name"
    => name
end

unit Main
    uses console, files
    out Text
    do io.WriteLine("Loading")
    => Name("missing.json")
end
```

A server passes its state to the next call of a unit that returns a call to itself. Keep `Route` without `uses`, so that it can be tested alone.

```nave
import "../std/core.nave" as core
import "../std/http.nave" as http
import "../std/io.nave" as io

unit Route
    request: http.Request
    count: Int
    out http.Response
    if request.method == "GET" and request.path == "/hello"
        => http.Reply(200, "Hello " + core.OrText(http.QueryOf(request, "name"), "you") + ", visit " + toText(count))
    end
    => http.ReplyJson(404, toJson(error: "not found"))
end

unit Serve
    server: http.Server
    count: Int
    uses network
    out Text
    let request = try http.Next(server) else error
    do http.Respond(request, Route(request, count))
    => Serve(server, count + 1)
end

unit Main
    uses console, network
    out Text
    let server = try http.Listen("127.0.0.1", 8080) else error
    do io.WriteLine("Ready")
    => Serve(server, 1)
end
```

## Contracts

These are complete, with the same notation as in the guide. The test suite compares them with the source, so do not open it. Every `ResultX` is `(ok: Bool, value: X, error: Text)`, such as `ResultServer` with a `Server`, and is only listed when its `value` has another type.

```
# http.nave, server
record Header(name: Text, value: Text)
record Request(id: Int, method: Text, path: Text, query: Text, headers: List[Header], body: Text)
record Response(status: Int, headers: List[Header], body: Text)
record Server(id: Int, port: Int, limit: Int)  # limit is the largest body, 1048576 bytes: http.Server(server, limit: 5000)
Listen(host: Text, port: Int) uses network out ResultServer  # "127.0.0.1" is this computer only, port 0 picks a free one
ListenSecure(host: Text, port: Int, certificate: Text, key: Text) uses network out ResultServer  # HTTPS, with the contents of the two PEM files
Workers(server: Server, count: Int) uses network out core.ResultBool  # goes on as count processes, 0 is one per processor. Call it after Listen and before sqlite.Open. They share no values
Next(server: Server) uses network out ResultRequest  # waits for a request. Fails only when the server cannot go on
Respond(request: Request, response: Response) uses network out Bool
Close(server: Server) uses network out Bool
QueryOf(request: Request, name: Text) out core.MaybeText  # first value, decoded: "+" and %20 are spaces. "?q=" gives ""
CookieOf(request: Request, name: Text) out core.MaybeText
HeaderOf(headers: List[Header], name: Text) out core.MaybeText  # name in any case
Reply(status: Int, body: Text) out Response  # text/plain
ReplyJson(status: Int, json: Text) out Response  # json is finished JSON, as from toJson
EscapeHtml(value: Text) out Text  # for text from outside in an HTML page
WithHeader(response: Response, name: Text, value: Text) out Response  # adds a header
# http.nave, client, for http:// and https:// URLs, no redirects
record Call(method: Text, url: Text, headers: List[Header], body: Text, timeout: Int, limit: Int)
Get(url: Text) uses network out ResultResponse  # ok is true for every status
PostJson(url: Text, json: Text) uses network out ResultResponse
NewCall(method: Text, url: Text) out Call  # then change it: http.Call(call, body: "x", timeout: 5000)
Send(outgoing: Call) uses network out ResultResponse
```

- A request's `path` and `query` are as sent, without the `?`. Use `url.Segments(request.path)` for the decoded parts.
- Received header names have small letters, and values have no surrounding spaces.
- `Next` answers invalid, slow and too large requests itself (400, 408, 413), so they never reach the program.
- `Respond` adds Content-Length, and sends no body for HEAD, 204 and 304. An empty response is `http.Response(204, [], "")`.

```
# url.nave
record Parameter(name: Text, value: Text)
record Url(scheme: Text, host: Text, port: Int, target: Text)
Segments(path: Text) out List[Text]  # "/tasks/7" gives ["tasks", "7"], "/" gives none, "/tasks/" ends with ""
Encode(value: Text) out Text
Decode(value: Text) out core.ResultText
ParseQuery(query: Text) out List[Parameter]
BuildQuery(parameters: List[Parameter]) out Text
Parse(url: Text) out ResultUrl

# sqlite.nave
record Database(id: Int)
record Value(kind: Text, number: Int, decimal: Decimal, text: Text)  # kind: int, decimal, text, bytes, null, or missing
record Row(columns: List[Text], values: List[Value])
record ResultRows(ok: Bool, value: List[Row], error: Text)
Open(path: Text) uses files out ResultDatabase  # creates the file when missing. ":memory:" is not stored
Close(database: Database) uses files out Bool
Script(database: Database, sql: Text) uses files out core.ResultBool  # one or more statements without values
Run(database: Database, sql: Text, values: List[Value]) uses files out core.ResultInt  # one statement, gives the rows changed
Query(database: Database, sql: Text, values: List[Value]) uses files out ResultRows  # one statement, gives all rows
Begin(database: Database) uses files out core.ResultBool
Finish(database: Database, keep: Bool) uses files out core.ResultBool  # stores the changes since Begin, or undoes them when keep is false
LastId(database: Database) uses files out Int  # id of the last inserted row
OfInt(value: Int) out Value
OfDecimal(value: Decimal) out Value
OfText(value: Text) out Value
OfBool(value: Bool) out Value  # stored as 1 or 0
OfBytes(bytes: List[Int]) out Value
Null() out Value
IntOf(row: Row, column: Text) out core.ResultInt  # another kind or an unknown column is an error
DecimalOf(row: Row, column: Text) out core.ResultDecimal
TextOf(row: Row, column: Text) out core.ResultText
BoolOf(row: Row, column: Text) out core.ResultBool
BytesOf(row: Row, column: Text) out encoding.ResultBytes
IsNull(row: Row, column: Text) out Bool
ValueOf(row: Row, column: Text) out Value
```

- Write `?` or `?1`, `?2` in the SQL for each value, and never join outside text into it. Plain values become a `Value`, also in `append`: `sqlite.Query(db, "SELECT id, name FROM t WHERE id = ? OR name = ?", [5, name])`. Without values, pass `[]`. In a `let`, state the type: `List[sqlite.Value](5, name)`.
- `Item(row)` reads each field of a record from the column with its name, and `Item(row, tags: tags)` all but the named ones. `List[Item](rows)` gives a plain `List[Item]` of all rows, and `List[Text](rows)` or `List[Int](rows)` rows with one column: `List[Int](rows)[0]` for a `COUNT(*)`. A null or missing column stops the program, but a `core.MaybeText` field can be null.
- Foreign keys are checked, also `ON DELETE CASCADE`. SQLite's `lower()` and `LIKE` fold only A to Z, and `instr(a, b) > 0` searches without wildcards.
- A transaction puts its changes in a unit of their own, which can use `try` freely:

```
do try sqlite.Begin(db)
let changed = Change(db, task)
do try sqlite.Finish(db, changed.ok)
=> changed
```

```
# json.nave, reading
record Document(nodes: List[Node], places: List[Int])
record Node(kind: Text, key: Text, value: Text, parent: Int)  # kind: object, array, text, number, bool, null
record ResultTexts(ok: Bool, value: List[Text], error: Text)
record ResultInts(ok: Bool, value: List[Int], error: Text)
Parse(source: Text) out ResultDocument
TextAt(document: Document, path: Text) out core.ResultText  # path such as "items.0.price", "" is the root
IntAt(document: Document, path: Text) out core.ResultInt  # 2.0, "2" and true are errors
DecimalAt(document: Document, path: Text) out core.ResultDecimal
BoolAt(document: Document, path: Text) out core.ResultBool
TextsAt(document: Document, path: Text) out ResultTexts  # a whole array. Anything else, also inside it, is an error
IntsAt(document: Document, path: Text) out ResultInts
Find(document: Document, path: Text) out core.MaybeInt  # position in nodes. present tells whether the path exists
Member(document: Document, position: Int, name: Text) out core.MaybeInt
Children(document: Document, position: Int) out List[Int]
# json.nave, writing. Only for names that are not fixed, otherwise use toJson
record Raw(json: Text)  # finished JSON, which toJson inserts unchanged
record Field(name: Text, json: Text)  # json is finished JSON
Object(fields: List[Field]) out Text
Array(values: List[Text]) out Text  # values are finished JSON
Quote(value: Text) out Text
Write(document: Document, position: Int) out Text
```

- Lookups never stop the program. A missing path, another kind or a document that is not an object gives an error, or `present` false.
- `toJson` gives a Text, so nest objects as records, or as `json.Raw`: `toJson(total: 5, by_name: json.Raw(json.Object([json.Field(name, toJson(2))])))`.

```
# crypto.nave, needs OpenSSL on the computer
Random(bytes: Int) uses clock out Text  # 1 to 256 random bytes as hex digits
Same(first: Text, second: Text) out Bool  # for tokens and signatures, in constant time
Sha256(value: Text) out Text  # hex digits. Not for passwords
Sign(key: Text, value: Text) out Text  # HMAC with SHA-256, for example to check a webhook
HashHex(algorithm: Text, hex: Text) out Text  # algorithm "SHA256", "SHA512" or "SHA1", bytes as small hex digits
SignHex(key: Text, hex: Text) out Text
StretchHex(password: Text, salt: Text, rounds: Int) out Text  # PBKDF2
HashPassword(password: Text) uses clock out Text  # store this text, never the password
CheckPassword(password: Text, stored: Text) out Bool
XorHex(first: Text, second: Text) out Text

# postgres.nave. Values, rows, ResultRows and the units that read them are those of sqlite.nave. Write $1, $2 for values
record Database(id: Int, timeout: Int)
Open(url: Text) uses network, clock out ResultDatabase  # "postgres://user:password@host:5432/name". Encrypted unless local or with ?sslmode=disable
Close(database: Database) uses network out Bool
Script(database: Database, sql: Text) uses network out core.ResultBool
Begin(database: Database) uses network out core.ResultBool
Finish(database: Database, keep: Bool) uses network out core.ResultBool
Run(database: Database, sql: Text, values: List[sqlite.Value]) uses network out core.ResultInt
Query(database: Database, sql: Text, values: List[sqlite.Value]) uses network out sqlite.ResultRows  # also INSERT ... RETURNING id

# mysql.nave, for MySQL and MariaDB. Like postgres.nave, but write ? for each value
record Database(id: Int, timeout: Int)
Open(url: Text) uses network, clock out ResultDatabase  # "mysql://user:password@host:3306/name". Encrypted unless local or with ?sslmode=disable
Close(database: Database) uses network out Bool
Script(database: Database, sql: Text) uses network out core.ResultBool
Begin(database: Database) uses network out core.ResultBool
Finish(database: Database, keep: Bool) uses network out core.ResultBool  # keep must be false after a statement that failed
Run(database: Database, sql: Text, values: List[sqlite.Value]) uses network out core.ResultInt
Query(database: Database, sql: Text, values: List[sqlite.Value]) uses network out sqlite.ResultRows
LastId(database: Database) uses network out Int

# accounts.nave, users and logins in an SQLite database
record User(id: Int, name: Text)
Setup(database: sqlite.Database) uses files out core.ResultBool  # creates its tables. Call it after sqlite.Open
Register(database: sqlite.Database, name: Text, password: Text) uses files, clock out core.ResultInt  # gives the id. "the name is taken", or the name or password has a wrong length
Login(database: sqlite.Database, name: Text, password: Text) uses files, clock out core.ResultText  # gives a token for 30 days. "wrong name or password" or "too many attempts, wait a minute"
UserOf(database: sqlite.Database, token: Text) uses files, clock out ResultUser  # "not logged in"
Logout(database: sqlite.Database, token: Text) uses files out core.ResultInt  # gives the number of logins ended
SetPassword(database: sqlite.Database, user: Int, password: Text) uses files, clock out core.ResultBool  # without the old one. Ends all logins
ChangePassword(database: sqlite.Database, user: User, old: Text, password: Text) uses files, clock out core.ResultBool  # ends all logins
Remove(database: sqlite.Database, user: Int) uses files out core.ResultInt
TokenOf(request: http.Request) out Text  # from the cookie or Authorization: Bearer
WithLogin(response: http.Response, token: Text) out http.Response  # sets the cookie
WithLogout(response: http.Response) out http.Response  # clears the cookie. Call Logout too
```

- A protected request: `let user = try accounts.UserOf(db, accounts.TokenOf(request)) else http.Reply(401, "log in first")`. Other tables can refer to `nave_users(id)`. Passwords take 0.2 seconds to check, so use `http.Workers`.

```
# io.nave, console
Write(text: Text) uses console out Bool
WriteLine(text: Text) uses console out Bool
WriteError(text: Text) uses console out Bool  # a line on standard error
ReadLine() uses console out core.ResultText  # ok is false after the last line
ReadAll() uses console out core.ResultText
# io.nave, files line by line
record Stream(id: Int)
OpenRead(path: Text) uses files out ResultStream
OpenWrite(path: Text) uses files out ResultStream  # replaces the file
OpenAppend(path: Text) uses files out ResultStream
NextLine(stream: Stream) uses files out core.ResultText
Send(stream: Stream, text: Text) uses files out core.ResultBool
Close(stream: Stream) uses files out core.ResultBool

# fs.nave
record ResultNames(ok: Bool, value: List[Text], error: Text)
Read(path: Text) uses files out core.ResultText
Write(path: Text, content: Text) uses files out core.ResultInt  # bytes written
Append(path: Text, content: Text) uses files out core.ResultInt
Replace(path: Text, content: Text) uses files out core.ResultText  # a crash leaves the old or the new content. Gives the path
ReadBytes(path: Text) uses files out encoding.ResultBytes
WriteBytes(path: Text, bytes: List[Int]) uses files out core.ResultInt
Size(path: Text) uses files out core.ResultInt  # bytes
Exists(path: Text) uses files out Bool
IsFile(path: Text) uses files out Bool
IsDirectory(path: Text) uses files out Bool
ListNames(path: Text) uses files out ResultNames  # sorted, without the directory
MakeDirectory(path: Text) uses files out core.ResultText  # fails when it exists
Remove(path: Text) uses files out core.ResultText  # a file or an empty directory
Rename(source: Text, target: Text) uses files out core.ResultText  # fails when the target exists
Copy(source: Text, target: Text) uses files out core.ResultText  # fails when the target exists
JoinPath(first: Text, second: Text) out Text
FileName(path: Text) out Text
Parent(path: Text) out Text
Extension(path: Text) out Text  # ".txt"

# time.nave, moments are Int milliseconds since 1970 in UTC, durations Int milliseconds
record Date(year: Int, month: Int, day: Int, hour: Int, minute: Int, second: Int, millisecond: Int)
Now() uses clock out Int
Steady() uses clock out Int  # nanoseconds, to measure elapsed time
Sleep(duration: Int) uses clock out Bool
Seconds(count: Int) out Int
Minutes(count: Int) out Int
Hours(count: Int) out Int
Days(count: Int) out Int
ToDate(moment: Int) out Date
FromDate(date: Date) out core.ResultInt  # impossible dates are errors
FormatMoment(moment: Int) out Text  # "2027-01-02T03:04:05.000Z"
ParseMoment(value: Text) out core.ResultInt  # reads that, or "2027-01-02"
FormatDuration(duration: Int) out Text  # "1h 2m 3.004s"
Weekday(moment: Int) out Int  # 1 is Monday
IsLeapYear(year: Int) out Bool
DaysInMonth(year: Int, month: Int) out Int

# exact.nave, exact base-10 numbers. 12.50 is Number(1250, 2). Overflow stops the program
record Number(units: Int, places: Int)
Of(units: Int, places: Int) out Number
Parse(value: Text) out ResultNumber  # keeps the places as written
Show(value: Number) out Text
Add(a: Number, b: Number) out Number  # keeps the larger number of places
Subtract(a: Number, b: Number) out Number
Multiply(a: Number, b: Number) out Number
Divide(a: Number, b: Number, places: Int) out Number  # halves go to the even digit
Round(value: Number, places: Int) out Number  # halves go to the even digit. Adds zeros when needed
Compare(a: Number, b: Number) out Int  # -1, 0 or 1
ToDecimal(value: Number) out Decimal

# encoding.nave, bytes are List[Int] from 0 to 255
record ResultBytes(ok: Bool, value: List[Int], error: Text)
ToUtf8(text: Text) out List[Int]
FromUtf8(bytes: List[Int]) out core.ResultText
CodePoints(text: Text) out List[Int]
FromCodePoints(codes: List[Int]) out core.ResultText
ToHex(bytes: List[Int]) out Text
FromHex(text: Text) out ResultBytes
ToBase64(bytes: List[Int]) out Text
FromBase64(text: Text) out ResultBytes

# net.nave, TCP. Operations give up after 30 seconds: net.Connection(connection, timeout: 5000)
record Listener(id: Int, port: Int)
record Connection(id: Int, timeout: Int)
Listen(host: Text, port: Int) uses network out ResultListener
Accept(listener: Listener, timeout: Int) uses network out ResultConnection
Connect(host: Text, port: Int) uses network out ResultConnection
Secure(connection: Connection, host: Text) uses network out ResultConnection  # TLS as a client, checks the certificate
Receive(connection: Connection) uses network out core.ResultText  # what has arrived, at most 64 KB
ReceiveLine(connection: Connection) uses network out core.ResultText
ReceiveBytes(connection: Connection) uses network out encoding.ResultBytes
Send(connection: Connection, text: Text) uses network out core.ResultBool
SendBytes(connection: Connection, bytes: List[Int]) uses network out core.ResultBool
Peer(connection: Connection) uses network out Text
Close(connection: Connection) uses network out Bool
StopListening(listener: Listener) uses network out Bool
```
