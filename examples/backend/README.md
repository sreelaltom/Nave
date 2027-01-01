# Tasks backend

A small JSON API that keeps tasks in a file.

```sh
nave run examples/backend/main.nave 8080 tasks.json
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

- [tasks.nave](tasks.nave) holds the records, the changes and the file format.
- [routes.nave](routes.nave) turns a request and the tasks into an answer and the new tasks. It has no effects.
- [main.nave](main.nave) listens, stores each change before the client hears about it, and repeats.

The server accepts only clients on the same computer and has no accounts or passwords. The whole file is written for each change, so this design suits small amounts of data. `tests/test_network.py` tests it on both backends.
