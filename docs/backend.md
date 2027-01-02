# Build a backend

This guide builds a small server with users, logins and a database, tests it, and puts it on the internet with HTTPS. It assumes that you have read [Getting started](getting-started.md). The test suite builds the programs on this page and sends them requests.

## What you need

| For | Ubuntu and Debian package |
| --- | --- |
| The compiler, see [Install](getting-started.md#install) | `g++` and `make` |
| SQLite databases | `libsqlite3-0` |
| HTTPS, passwords and hashes | `libssl3` or `libssl3t64` |
| The examples with `curl` | `curl` |

Most systems have all but the first already. Only the last three are needed on the computer that runs a finished program.

## The smallest server

Save this as `small.nave`.

```nave file="small.nave"
import "std/http.nave" as http

unit Serve
    server: http.Server
    uses network
    out Text
    let request = try http.Next(server) else error
    do http.Respond(request, http.Reply(200, "You asked for " + request.path))
    => Serve(server)
end

unit Main
    port: Int
    uses network
    out Text
    let server = try http.Listen("127.0.0.1", port) else error
    => Serve(server)
end
```

```sh
nave run small.nave 8080
curl http://127.0.0.1:8080/tea
```

`Next` waits for a request and `Respond` answers it. `Serve` then calls itself for the next one, which uses no extra memory. Ctrl+C stops the server.

## Store data

The rest of this page builds a service where each user keeps notes. Put its files in one folder. The first, `store.nave`, holds everything that knows about the database.

```nave file="store.nave"
import "std/core.nave" as core
import "std/sqlite.nave" as sqlite
import "std/text.nave" as text

export record Note
    id: Int
    content: Text
end

export record ResultNotes
    ok: Bool
    value: List[Note]
    error: Text
end

# Creates the table when it is missing. nave_users is the table of the accounts library.
export unit Setup
    database: sqlite.Database
    uses files
    out core.ResultBool
    let owner = "user INTEGER NOT NULL REFERENCES nave_users(id) ON DELETE CASCADE"
    => sqlite.Script(database, "CREATE TABLE IF NOT EXISTS notes (id INTEGER PRIMARY KEY, " + owner + ", content TEXT NOT NULL)")
end

export unit All
    database: sqlite.Database
    user: Int
    uses files
    out ResultNotes
    let rows = try sqlite.Query(database, "SELECT id, content FROM notes WHERE user = ? ORDER BY id LIMIT 1000", [user])
    => List[Note](rows)
end

# Gives the id of the new note.
export unit Add
    database: sqlite.Database
    user: Int
    content: Text
    uses files
    out core.ResultInt
    do try sqlite.Run(database, "INSERT INTO notes (user, content) VALUES (?, ?)", [user, content])
    => sqlite.LastId(database)
end

# Gives the number of notes removed, which is 0 for a note of another user.
export unit Remove
    database: sqlite.Database
    user: Int
    id: Int
    uses files
    out core.ResultInt
    => sqlite.Run(database, "DELETE FROM notes WHERE id = ? AND user = ?", [id, user])
end

export unit Check
    content: Text
    out core.ResultText
    let trimmed = text.Trim(content)
    if trimmed == "" or size(trimmed) > 2000
        => fail "a note must have 1 to 2000 characters"
    end
    => trimmed
end

test "notes need content"
    Check(" tea ").value == "tea"
    not Check("  ").ok
end
```

- A `?` stands for each value from outside. Never join such a text into the SQL.
- Every statement about a note names its user, so that nobody reaches the notes of others.
- `nave test store.nave` runs the test at the end.

## Answer requests

`routes.nave` turns a request into a response. It does not know about connections, so tests can call it directly.

```nave file="routes.nave"
import "std/accounts.nave" as accounts
import "std/http.nave" as http
import "std/json.nave" as json
import "std/sqlite.nave" as sqlite
import "std/text.nave" as text
import "std/url.nave" as url
import "store.nave" as store

unit Problem
    status: Int
    message: Text
    out http.Response
    => http.ReplyJson(status, toJson(error: message))
end

# The reason stays on the server, as it can reveal paths and table names.
unit Broken
    out http.Response
    => Problem(500, "the database does not work")
end

# POST /register and POST /login with {"name": "...", "password": "..."}.
unit Enter
    request: http.Request
    database: sqlite.Database
    uses files, clock
    out http.Response
    let body = try json.Parse(request.body) else Problem(400, error)
    let name = try json.TextAt(body, "name") else Problem(422, error)
    let password = try json.TextAt(body, "password") else Problem(422, error)
    if request.path == "/register"
        let id = try accounts.Register(database, name, password) else Problem(422, error)
        => http.ReplyJson(201, toJson(id: id))
    end
    let token = try accounts.Login(database, name, password) else Problem(401, error)
    => accounts.WithLogin(http.ReplyJson(200, toJson(token: token)), token)
end

# GET /notes, POST /notes with {"content": "..."}, and DELETE /notes/ID.
unit Notes
    request: http.Request
    database: sqlite.Database
    user: Int
    path: List[Text]
    uses files
    out http.Response
    if size(path) == 1 and request.method == "GET"
        let notes = try store.All(database, user) else Broken()
        => http.ReplyJson(200, toJson(notes))
    else if size(path) == 1 and request.method == "POST"
        let body = try json.Parse(request.body) else Problem(400, error)
        let sent = try json.TextAt(body, "content") else Problem(422, error)
        let content = try store.Check(sent) else Problem(422, error)
        let id = try store.Add(database, user, content) else Broken()
        => http.ReplyJson(201, toJson(store.Note(id, content)))
    else if size(path) == 2 and request.method == "DELETE"
        let id = try text.ParseInt(path[1]) else Problem(404, "no such note")
        let removed = try store.Remove(database, user, id) else Broken()
        if removed == 1
            => http.Response(204, [], "")
        end
    end
    => Problem(404, "not found")
end

export unit Route
    request: http.Request
    database: sqlite.Database
    uses files, clock
    out http.Response
    let path = url.Segments(request.path)
    if request.method == "POST" and (request.path == "/register" or request.path == "/login")
        => Enter(request, database)
    end
    let user = try accounts.UserOf(database, accounts.TokenOf(request)) else Problem(401, "log in first")
    if size(path) > 0 and path[0] == "notes"
        => Notes(request, database, user.id, path)
    end
    => Problem(404, "not found")
end

# A request as a client would send it.
unit Ask
    database: sqlite.Database
    method: Text
    path: Text
    token: Text
    body: Text
    uses files, clock
    out http.Response
    => Route(http.Request(0, method, path, "", [http.Header("authorization", "Bearer " + token)], body), database)
end

test "a user keeps notes"
    let database = try sqlite.Open(":memory:")
    do try accounts.Setup(database)
    do try store.Setup(database)
    let form = toJson(name: "ann", password: "correct horse")
    let registered = Ask(database, "POST", "/register", "", form)
    registered.status == 201
    let answer = Ask(database, "POST", "/login", "", form)
    let body = try json.Parse(answer.body)
    let token = try json.TextAt(body, "token")
    let refused = Ask(database, "GET", "/notes", "wrong", "")
    refused.status == 401
    let added = Ask(database, "POST", "/notes", token, toJson(content: "Buy tea"))
    added.body == toJson(id: 1, content: "Buy tea")
    let removed = Ask(database, "DELETE", "/notes/1", token, "")
    removed.status == 204
end
```

- `try … else` returns the response for a failure at once, so the rest of a unit deals with what worked.
- The database `":memory:"` is empty and disappears with the test.
- [Accounts](standard-library.md#accounts) explains what the login protects against.

## Start the server

`main.nave` connects the parts. With a certificate it serves HTTPS to everyone, and without one HTTP to this computer only.

```nave file="main.nave"
import "std/accounts.nave" as accounts
import "std/fs.nave" as fs
import "std/http.nave" as http
import "std/io.nave" as io
import "std/sqlite.nave" as sqlite
import "std/time.nave" as time
import "routes.nave" as routes
import "store.nave" as store

unit Listen
    port: Int
    certificate: Text
    key: Text
    uses files, network
    out http.ResultServer
    if certificate == ""
        => http.Listen("127.0.0.1", port)
    end
    let first = try fs.Read(certificate)
    let second = try fs.Read(key)
    => http.ListenSecure("0.0.0.0", port, first, second)
end

unit Open
    path: Text
    uses files
    out sqlite.ResultDatabase
    let database = try sqlite.Open(path)
    do try sqlite.Script(database, "PRAGMA journal_mode = WAL")
    do try accounts.Setup(database)
    do try store.Setup(database)
    => database
end

unit Serve
    server: http.Server
    database: sqlite.Database
    uses console, files, network, clock
    out Text
    let request = try http.Next(server) else error
    let start = time.Steady()
    let response = routes.Route(request, database)
    do http.Respond(request, response)
    let done = time.Steady()
    do io.WriteLine(request.method + " " + request.path + " " + toText(response.status) + " " + toText((done - start) / 1000) + " us")
    => Serve(server, database)
end

unit Main
    port: Int
    path: Text
    certificate: Text
    key: Text
    uses console, files, network, clock
    out Text
    let server = try Listen(port, certificate, key) else error
    do io.WriteLine("Listening on port " + toText(server.port))
    # What follows runs in four processes, each with its own connection to the database.
    do try http.Workers(server, 4) else error
    let database = try Open(path) else error
    => Serve(server, database)
end
```

```sh
nave test main.nave
nave run main.nave 8080 notes.db "" ""
curl http://127.0.0.1:8080/register -d '{"name": "ann", "password": "correct horse"}'
curl http://127.0.0.1:8080/login -d '{"name": "ann", "password": "correct horse"}'
curl http://127.0.0.1:8080/notes -H 'Authorization: Bearer TOKEN' -d '{"content": "Buy tea"}'
curl http://127.0.0.1:8080/notes -H 'Authorization: Bearer TOKEN'
```

Put the token from the second answer in the place of `TOKEN`. The four [workers](standard-library.md#several-requests-at-once) answer at the same time. When one fails, the program writes the error and starts another.

## Put it on a server

The finished program is one file. The server needs Linux on x86-64 with glibc 2.34 or later, such as Ubuntu 22.04, and the two libraries above. It needs neither Nave nor a compiler.

```sh
nave build main.nave -o notes
scp notes me@example.com:
```

A service manager starts the program again after a crash or restart of the computer. With systemd, save this as `/etc/systemd/system/notes.service`:

```ini
[Unit]
Description=Notes
After=network-online.target

[Service]
ExecStart=/opt/notes/notes 443 /var/lib/notes/notes.db %d/certificate %d/key
LoadCredential=certificate:/etc/letsencrypt/live/example.com/fullchain.pem
LoadCredential=key:/etc/letsencrypt/live/example.com/privkey.pem
StateDirectory=notes
DynamicUser=yes
AmbientCapabilities=CAP_NET_BIND_SERVICE
Restart=always

[Install]
WantedBy=multi-user.target
```

```sh
sudo install -D notes /opt/notes/notes
sudo systemctl enable --now notes
journalctl -u notes -f
```

The certificate comes from an authority such as Let's Encrypt, whose tools work independently of Nave. The program reads it only at the start, so restart the service after each renewal. This service file has not been part of the tests.

## Keep it running

- **Logs.** What the program writes appears in `journalctl`. Do not write passwords, tokens or bodies. Use `io.WriteError` for problems.
- **Backups.** `sqlite3 notes.db ".backup copy.db"`, from the package `sqlite3`, makes a complete copy while the server runs. Do not copy only `notes.db`, as the newest changes can be in `notes.db-wal`.
- **Updates.** Replace the program and restart the service. Requests that are being answered at that moment are lost, because a program cannot finish them when it is stopped. Changes that were answered are stored.
- **A database server.** SQLite suits one computer. When several computers need the same data, use [Postgres](standard-library.md#postgres) or [MySQL](standard-library.md#mysql), whose units have the same names and rows. The [accounts library](standard-library.md#accounts) only works with SQLite.
- **Changed tables.** `CREATE TABLE IF NOT EXISTS` does not change a table that exists. Keep a number with `PRAGMA user_version`, and run an `ALTER TABLE` for each step that the file has not had.
- **Memory.** Each worker has its own, so more workers use more. See the [measurements](../benchmarks/README.md#http-backend).

## Before it is public

- Serve HTTPS. Without it, anyone on the way can read passwords and tokens.
- Check every value from outside, and give `http.Server(server, limit: 100000)` to `Serve` when bodies should be smaller than 1 MB.
- Use `http.EscapeHtml` for every text from outside that becomes a part of an HTML page. Without it, a visitor could add scripts.
- `request.path` can hold `..`, as in `/../secret`. Compare it with the paths that you know, and never use it as the name of a file.
- Answer `GET` without changing anything, because other sites can make a browser send it with the login cookie.
- Return a general message for failures of the database, as `Broken` does.
- Limit how many accounts a client can register. The library only limits wrong passwords.

Nave is a prototype. Nobody has independently reviewed the security of its server, and it has not run for months under real load. What else is missing is listed for [HTTP](standard-library.md#limits) and [accounts](standard-library.md#accounts).
