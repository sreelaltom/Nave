# Tasks backend

A small JSON API that keeps tasks in an SQLite database. It needs the SQLite library, which is the package `libsqlite3-0` on Debian and Ubuntu.

```sh
nave run examples/backend/main.nave 8080 tasks.db
curl http://127.0.0.1:8080/tasks -d '{"title": "Buy tea"}'
curl http://127.0.0.1:8080/tasks/1 -X PUT -d '{"done": true}'
curl 'http://127.0.0.1:8080/tasks?done=true'
```

| Request | Answer |
| --- | --- |
| `GET /tasks`, with an optional `?done=true` or `?done=false` | 200 and a list |
| `POST /tasks` with `title` | 201 and the task, or 422 for an invalid title |
| `GET /tasks/ID` | 200 and the task, or 404 |
| `PUT /tasks/ID` with `title`, `done` or both | 200 and the task |
| `DELETE /tasks/ID` | 204 |

- [tasks.nave](tasks.nave) holds the table, the SQL statements and the record of a task, whose fields are also its columns and its JSON.
- [routes.nave](routes.nave) turns a request into an answer. With the database `":memory:"` it can be tested without a server.
- [main.nave](main.nave) listens and starts four workers. Each opens the database and answers one request after another.

The database uses a write-ahead log, so that reading and writing do not wait for each other. SQLite keeps it in `tasks.db-wal` and `tasks.db-shm` while the server runs, and these belong to the database.

The server accepts only clients on the same computer and has no accounts or passwords. `GET /tasks` gives all tasks at once, so a larger service would divide the list into pages. `tests/test_network.py` tests it on both backends.
