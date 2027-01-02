# Accounts server

A JSON API with registration, login and logout. It needs the libraries of SQLite and OpenSSL, which are the packages `libsqlite3-0` and `libssl3` or `libssl3t64` on Debian and Ubuntu.

```sh
nave run examples/accounts/main.nave 8080 accounts.db
curl http://127.0.0.1:8080/register -d '{"name": "ann", "password": "correct horse"}'
curl http://127.0.0.1:8080/login -d '{"name": "ann", "password": "correct horse"}'
curl http://127.0.0.1:8080/me -H 'Authorization: Bearer TOKEN'
curl http://127.0.0.1:8080/logout -X POST -H 'Authorization: Bearer TOKEN'
```

| Request | Answer |
| --- | --- |
| `POST /register` with `name` and `password` | 201 and the id, 409 when the name is taken, or 422 for a wrong length |
| `POST /login` with `name` and `password` | 200 and a token, which is also set as a cookie, 401, or 429 after ten wrong passwords |
| `GET /me` | 200 and the user, or 401 |
| `POST /logout` | 204 |

A browser sends the cookie by itself, and other programs send the token in a header. The unit `ForUser` in [main.nave](main.nave) is the place for requests that need a login. To use this on the internet, serve it over [HTTPS](../../docs/standard-library.md#serve-https). The [accounts library](../../docs/standard-library.md#accounts) explains what it protects against and what is missing. `tests/test_accounts.py` tests it on both backends.
