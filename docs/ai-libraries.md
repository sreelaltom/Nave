# Input, files, time and data for AI models

Read this after the [AI guide](ai-guide.md) when a program needs these libraries. `T` stands for a type, and `ResultT` is a record with `ok`, `value: T` and `error`.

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
    => http.ReplyJson(404, "{\"error\":\"not found\"}")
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

- `io.nave`, uses console: `Write(text)`, `WriteLine(text)`, `WriteError(text)` (give Bool), `ReadLine()`, `ReadAll()` (give ResultText). After the last line, `ok` is false.
- `io.nave`, uses files: `OpenRead(path)`, `OpenWrite(path)`, `OpenAppend(path)` give `ResultStream`, whose `value` is a `Stream` for `NextLine(stream)` (ResultText), `Send(stream, text)` and `Close(stream)` (ResultBool).
- `fs.nave`, uses files: `Read(path)` (ResultText), `Write(path, content)`, `Append(path, content)`, `Size(path)` (each ResultInt, in bytes), `Replace(path, content)` (ResultText, a write that a crash cannot leave half done), `ReadBytes(path)` (`encoding.ResultBytes`), `WriteBytes(path, bytes)` (ResultInt), `Exists(path)`, `IsFile(path)`, `IsDirectory(path)` (Bool), `ListNames(path)` (`ResultNames`, value `List[Text]`, sorted names without the directory), `MakeDirectory(path)`, `Remove(path)`, `Rename(source, target)`, `Copy(source, target)` (each ResultText). The last two and `MakeDirectory` fail when the target exists. Without `uses`: `JoinPath(first, second)`, `FileName(path)`, `Parent(path)`, `Extension(path)` (".txt").
- `http.nave`, uses network, for a server: `Listen(host, port)` (`ResultServer`), `Next(server)` (`ResultRequest`), `Respond(request, response)` and `Close(server)` (Bool). A Request has `method`, `path`, `query`, `headers`, `body: Text`. Without `uses`: `QueryOf(request, name)` and `HeaderOf(headers, name)` (MaybeText), `Reply(status, body)`, `ReplyJson(status, json)` and `WithHeader(response, name, value)` make a `Response(status, headers, body)`. Headers are `List[http.Header]` of `Header(name, value)`. Values arrive without surrounding spaces. The library answers invalid and slow requests, adds the length, and limits bodies to `limit: 1048576` bytes, changed with `http.Server(server, limit: 5000)`.
- `http.nave`, uses network, for a client: `Get(url)`, `PostJson(url, json)` and `Send(outgoing)` give a `ResultResponse`, which is ok for every status. For other requests, change the record of `NewCall(method, url)`: `http.Call(http.NewCall("PUT", url), headers: [http.Header("A", "b")], body: "x", timeout: 5000)`. No https and no redirects.
- `url.nave`: `Segments(path)` gives decoded parts, so `["tasks", "7"]` for "/tasks/7" and none for "/". `Encode(value)`, `Decode(value)` (ResultText), `ParseQuery(query)` and `BuildQuery(parameters)` with `List[url.Parameter]` of `name` and `value`, `Parse(url)` (`ResultUrl` with `scheme`, `host`, `port: Int`, `target`).
- `net.nave`, TCP, uses network: `Listen(host, port)` (`ResultListener`), `Accept(listener, timeout)` and `Connect(host, port)` (`ResultConnection`), `Receive(connection)`, `ReceiveLine(connection)` (ResultText), `ReceiveBytes(connection)` (`encoding.ResultBytes`), `Send(connection, text)`, `SendBytes(connection, bytes)` (ResultBool), `Peer(connection)` (Text), `Close(connection)`, `StopListening(listener)` (Bool). Operations give up after 30 seconds, changed with `net.Connection(connection, timeout: 5000)`.
- `sqlite.nave`, uses files: `Open(path)` (`ResultDatabase`), `Run(database, sql, values)` (ResultInt, rows changed), `Query(database, sql, values)` (`ResultRows`, value `List[sqlite.Row]`), `Script(database, sql)` (ResultBool, statements without values such as `CREATE TABLE`), `Begin(database)` and `Finish(database, keep)` (ResultBool, a transaction that is stored when `keep` is true and undone otherwise), `LastId(database)` (Int), `Close(database)` (Bool). Write `?` in the SQL for each value and never join text into it: `sqlite.Query(db, "SELECT name FROM t WHERE id = ?", [sqlite.OfInt(5)])`. Foreign keys are checked. With no values, pass `List[sqlite.Value]()`. Values: `OfText(value)`, `OfInt(value)`, `OfDecimal(value)`, `OfBool(value)` (stored as 1 or 0), `OfBytes(bytes)`, `Null()`. Cells: `TextOf(row, column)`, `IntOf(row, column)`, `DecimalOf(row, column)`, `BoolOf(row, column)`, `BytesOf(row, column)` give a result, as another kind or unknown column is an error. `IsNull(row, column)` (Bool), `ValueOf(row, column)` (`Value` with `kind: Text`).
  A transaction puts its changes in a unit of their own, which can use `try` freely:

```
do try sqlite.Begin(db)
let changed = Change(db, task)
do try sqlite.Finish(db, changed.ok)
=> changed
```

- `time.nave`: `Now()` (Int milliseconds since 1970, UTC), `Steady()` (nanoseconds, for elapsed time) and `Sleep(duration)` use clock. `Seconds(count)`, `Minutes(count)`, `Hours(count)`, `Days(count)` give milliseconds. `ToDate(moment)` and `FromDate(date)` (ResultInt) convert the record `Date(year, month, day, hour, minute, second, millisecond)`. `FormatMoment(moment)` gives "2027-01-02T03:04:05.000Z" and `ParseMoment(value)` (ResultInt) reads it or "2027-01-02" and rejects impossible dates. `FormatDuration(duration)`, `Weekday(moment)` (1 is Monday), `IsLeapYear(year)`, `DaysInMonth(year, month)`.
- `json.nave`: `Parse(source)` gives `ok`, `value: Document`, `error`. `TextAt(document, path)`, `IntAt(document, path)`, `DecimalAt(document, path)`, `BoolAt(document, path)` give a `ResultT` for a path such as "items.0.price". A Document has `nodes`, each with `kind: Text` (object, array, text, number, bool, null), `key` and `value: Text`. `TextsAt(document, path)` and `IntsAt(document, path)` read a whole array (`ResultTexts`, `ResultInts`, value `List[T]`). `Children(document, position)` gives the positions in an object or array, 0 being the root. `Find(document, path)` and `Member(document, position, name)` give a MaybeInt position. To create JSON, each giving Text without spaces: `Object(fields)` with `List[json.Field]` of `Field(name, json)`, `Array(values)`, `Quote(value)` for a Text, `toText` for a number or Bool, `Write(document, position)`. After a failed `Parse` every lookup finds nothing.
- `exact.nave`, exact base-10 `Number(units, places)`, so 12.50 is `Number(1250, 2)`: `Of(units, places)`, `Parse(value)` (`ResultNumber`), `Show(value)`, `Add(a, b)`, `Subtract(a, b)`, `Multiply(a, b)`, `Divide(a, b, places)`, `Round(value, places)`, `Compare(a, b)` (-1, 0, 1), `ToDecimal(value)`. `Parse` keeps the places as written, `Add` keeps the larger number of places, and `Round` adds zeros when needed. Halves round to the even digit. Overflow stops the program.
- `encoding.nave`, bytes are `List[Int]`: `ToUtf8(text)`, `FromUtf8(bytes)`, `CodePoints(text)`, `FromCodePoints(codes)`, `ToHex(bytes)`, `FromHex(text)`, `ToBase64(bytes)`, `FromBase64(text)`. The `From` units give a result to check.
