// SQLite for the runtime operations. This C source follows operations.hpp, and
// heap.hpp explains how it serves both backends.
//
// The library is loaded when a program opens its first database, so that other
// programs do not need it. Each database has at most one running statement, which
// db_start begins and db_end finishes. std/sqlite.nave always does both. The
// statements used last are kept prepared, as SQLite takes long to prepare them.
string database_source() {
    return R"NAVE(
#include <dlfcn.h>
enum { N_DATABASES = 16, N_KEPT = 16, N_ROW = 100, N_DONE = 101 };
typedef struct {
    void *handle, *statement;
    long long id;
    int before;             // All changes when the statement started.
    int oldest;             // The place for the next statement in kept.
    void *kept[N_KEPT];     // Statements that are not running.
} n_database;
struct n_sqlite {
    n_database open[N_DATABASES];
    long long count;
    char message[512];
    int (*open_v2)(const char *, void **, int, const char *);
    int (*close)(void *);
    int (*busy_timeout)(void *, int);
    const char *(*errmsg)(void *);
    int (*exec)(void *, const char *, void *, void *, void *);
    int (*prepare_v2)(void *, const char *, int, void **, const char **);
    int (*finalize)(void *);
    int (*reset)(void *);
    int (*clear_bindings)(void *);
    const char *(*sql)(void *);
    int (*step)(void *);
    int (*bind_parameter_count)(void *);
    int (*bind_text)(void *, int, const char *, int, void (*)(void *));
    int (*bind_blob)(void *, int, const void *, int, void (*)(void *));
    int (*bind_int64)(void *, int, long long);
    int (*bind_double)(void *, int, double);
    int (*bind_null)(void *, int);
    int (*column_count)(void *);
    const char *(*column_name)(void *, int);
    int (*column_type)(void *, int);
    const void *(*column_blob)(void *, int);
    const unsigned char *(*column_text)(void *, int);
    int (*column_bytes)(void *, int);
    long long (*column_int64)(void *, int);
    double (*column_double)(void *, int);
    int (*changes)(void *);
    int (*total_changes)(void *);
    long long (*last_insert_rowid)(void *);
};

static int n_sqlite_load(n_ops *r) {
    if (r->sqlite) return 1;
    void *library = N_C(dlopen)("libsqlite3.so.0", RTLD_NOW | RTLD_LOCAL);
    if (!library) { r->error = "the SQLite library libsqlite3.so.0 is not installed"; return 0; }
    struct n_sqlite *q = (struct n_sqlite *)N_C(malloc)(sizeof(*q));
    if (!q) n_stop(r, "allocation failed");
    for (size_t i = 0; i < sizeof(*q); ++i) ((char *)q)[i] = 0;
#define N_FIND(name) { void *found = N_C(dlsym)(library, "sqlite3_" #name); \
        if (!found) { N_C(free)(q); r->error = "the SQLite library has no sqlite3_" #name; return 0; } \
        N_C(memcpy)(&q->name, &found, sizeof(found)); }
    N_FIND(open_v2) N_FIND(close) N_FIND(busy_timeout) N_FIND(errmsg) N_FIND(exec) N_FIND(prepare_v2)
    N_FIND(finalize) N_FIND(reset) N_FIND(clear_bindings) N_FIND(sql) N_FIND(step) N_FIND(bind_parameter_count) N_FIND(bind_text) N_FIND(bind_blob)
    N_FIND(bind_int64) N_FIND(bind_double) N_FIND(bind_null) N_FIND(column_count) N_FIND(column_name)
    N_FIND(column_type) N_FIND(column_blob) N_FIND(column_text) N_FIND(column_bytes) N_FIND(column_int64) N_FIND(column_double)
    N_FIND(changes) N_FIND(total_changes) N_FIND(last_insert_rowid)
    r->sqlite = q;
    return 1;
}
// Keep a copy of the message, as the library reuses its memory.
static int n_sqlite_failed(n_ops *r, void *handle) {
    char *to = r->sqlite->message;
    const char *from = handle ? r->sqlite->errmsg(handle) : "out of memory";
    size_t left = N_C(strlen)(from), size = 0;
    while (left) {
        size_t part = (size_t)n_sequence((const unsigned char *)from + size, left);
        if (!part || size + part >= sizeof(r->sqlite->message)) break;
        for (; part; --part, --left) { to[size] = from[size]; ++size; }
    }
    to[size] = 0;
    r->error = to;
    return 0;
}
static n_database *n_database_at(n_ops *r, long long id) {
    r->error = NULL;
    n_database *d = r->sqlite && id > 0 ? &r->sqlite->open[(id - 1) % N_DATABASES] : NULL;
    if (d && d->id == id) return d;
    r->error = "database is not open";
    return NULL;
}
// A database with a statement.
static n_database *n_running(n_ops *r, long long id) {
    n_database *d = n_database_at(r, id);
    if (!d || d->statement) return d;
    r->error = "no statement is running";
    return NULL;
}
static int n_bound(n_ops *r, n_database *d, int code) { return !code || n_sqlite_failed(r, d->handle); }

N_OP(long long) n_op_db_open(n_ops *r, const char *path, long long timeout) {
    r->error = NULL;
    if (!n_sqlite_load(r)) return 0;
    struct n_sqlite *q = r->sqlite;
    for (int i = 0; i < N_DATABASES; ++i) {
        n_database *d = &q->open[i];
        if (d->id) continue;
        // Read, write and create.
        int code = q->open_v2(path, &d->handle, 6, NULL);
        // The file is first read here, so that other files are refused now.
        if (!code) code = q->busy_timeout(d->handle, (int)timeout);
        if (!code) code = q->exec(d->handle, "PRAGMA foreign_keys = ON; SELECT count(*) FROM sqlite_master", NULL, NULL, NULL);
        if (code) { n_sqlite_failed(r, d->handle); q->close(d->handle); return 0; }
        d->statement = NULL;
        d->id = q->count++ * N_DATABASES + i + 1;
        ++r->databases;
        return d->id;
    }
    r->error = "too many open databases";
    return 0;
}
// Stop the statement, which releases its locks, and keep it in place of the oldest.
static void n_end_statement(n_ops *r, n_database *d) {
    if (!d->statement) return;
    r->sqlite->reset(d->statement);
    r->sqlite->clear_bindings(d->statement);
    r->sqlite->finalize(d->kept[d->oldest]);
    d->kept[d->oldest] = d->statement;
    d->oldest = (d->oldest + 1) % N_KEPT;
    d->statement = NULL;
}
static int n_take_kept(n_ops *r, n_database *d, const char *sql) {
    for (int i = 0; i < N_KEPT; ++i) {
        const char *a = d->kept[i] ? r->sqlite->sql(d->kept[i]) : NULL, *b = sql;
        if (!a) continue;
        while (*a && *a == *b) { ++a; ++b; }
        if (*a != *b) continue;
        d->statement = d->kept[i];
        d->kept[i] = NULL;
        // Leave no gap in the order, so that the others stay for their time.
        for (; i != (d->oldest + N_KEPT - 1) % N_KEPT; i = (i + 1) % N_KEPT) {
            d->kept[i] = d->kept[(i + 1) % N_KEPT];
            d->kept[(i + 1) % N_KEPT] = NULL;
        }
        d->oldest = i;
        return 1;
    }
    return 0;
}
N_OP(int) n_op_db_close(n_ops *r, long long id) {
    n_database *d = n_database_at(r, id);
    if (!d) return 0;
    r->sqlite->finalize(d->statement);
    d->statement = NULL;
    for (int i = 0; i < N_KEPT; ++i) { r->sqlite->finalize(d->kept[i]); d->kept[i] = NULL; }
    r->sqlite->close(d->handle);
    d->id = 0;
    --r->databases;
    return 1;
}
// Run statements without values and drop their rows.
N_OP(int) n_op_db_script(n_ops *r, long long id, const char *sql) {
    n_database *d = n_database_at(r, id);
    return d && n_bound(r, d, r->sqlite->exec(d->handle, sql, NULL, NULL, NULL));
}
// Begin one statement and give the number of values it needs, or -1.
N_OP(long long) n_op_db_start(n_ops *r, long long id, const char *sql) {
    n_database *d = n_database_at(r, id);
    const char *rest = NULL;
    void *other = NULL;
    if (!d) return -1;
    struct n_sqlite *q = r->sqlite;
    n_end_statement(r, d);
    if (n_take_kept(r, d, sql)) {
        d->before = q->total_changes(d->handle);
        return q->bind_parameter_count(d->statement);
    }
    if (N_C(strlen)(sql) > INT_MAX) { r->error = "statement is too long"; return -1; }
    if (q->prepare_v2(d->handle, sql, -1, &d->statement, &rest)) { d->statement = NULL; return n_sqlite_failed(r, d->handle) - 1; }
    if (!d->statement) { r->error = "there is no SQL statement"; return -1; }
    // What follows may only be space and comments, or a second statement would be ignored.
    while (*rest) {
        int code = q->prepare_v2(d->handle, rest, -1, &other, &rest);
        if (code || other) {
            q->finalize(other);
            q->finalize(d->statement);
            d->statement = NULL;
            r->error = "only one SQL statement can run at a time";
            return -1;
        }
    }
    d->before = q->total_changes(d->handle);
    return q->bind_parameter_count(d->statement);
}
// The library copies values, as the collector can free texts before the statement ends.
#define N_COPY ((void (*)(void *))(intptr_t)-1)
N_OP(int) n_op_db_bind_text(n_ops *r, long long id, long long place, const char *text) {
    n_database *d = n_running(r, id);
    size_t size = N_C(strlen)(text);
    if (d && size > INT_MAX) { r->error = "text is too long"; return 0; }
    return d && n_bound(r, d, r->sqlite->bind_text(d->statement, (int)place, text, (int)size, N_COPY));
}
N_OP(int) n_op_db_bind_hex(n_ops *r, long long id, long long place, const char *hex) {
    n_database *d = n_running(r, id);
    size_t size;
    if (!d) return 0;
    const char *data = n_unhex(r, hex, &size);
    if (size > INT_MAX) { r->error = "value is too long"; return 0; }
    return n_bound(r, d, r->sqlite->bind_blob(d->statement, (int)place, data, (int)size, N_COPY));
}
N_OP(int) n_op_db_bind_int(n_ops *r, long long id, long long place, long long value) {
    n_database *d = n_running(r, id);
    return d && n_bound(r, d, r->sqlite->bind_int64(d->statement, (int)place, value));
}
N_OP(int) n_op_db_bind_decimal(n_ops *r, long long id, long long place, double value) {
    n_database *d = n_running(r, id);
    return d && n_bound(r, d, r->sqlite->bind_double(d->statement, (int)place, value));
}
N_OP(int) n_op_db_bind_null(n_ops *r, long long id, long long place) {
    n_database *d = n_running(r, id);
    return d && n_bound(r, d, r->sqlite->bind_null(d->statement, (int)place));
}
// 1 for a row, 0 at the end and -1 for an error.
N_OP(long long) n_op_db_step(n_ops *r, long long id) {
    n_database *d = n_running(r, id);
    if (!d) return -1;
    int code = r->sqlite->step(d->statement);
    return code == N_ROW ? 1 : code == N_DONE ? 0 : n_sqlite_failed(r, d->handle) - 1;
}
N_OP(long long) n_op_db_columns(n_ops *r, long long id) {
    n_database *d = n_running(r, id);
    return d ? r->sqlite->column_count(d->statement) : 0;
}
N_OP(const char *) n_op_db_name(n_ops *r, long long id, long long column) {
    n_database *d = n_running(r, id);
    const char *name = d ? r->sqlite->column_name(d->statement, (int)column) : NULL;
    return name && n_valid(r, name, N_C(strlen)(name)) ? n_keep_text(r, name, N_C(strlen)(name)) : "";
}
// 1 for an Int, 2 for a Decimal, 3 for Text, 4 for bytes and 5 for null.
N_OP(long long) n_op_db_kind(n_ops *r, long long id, long long column) {
    n_database *d = n_running(r, id);
    return d ? r->sqlite->column_type(d->statement, (int)column) : 5;
}
N_OP(const char *) n_op_db_text(n_ops *r, long long id, long long column) {
    n_database *d = n_running(r, id);
    if (!d) return "";
    const char *data = (const char *)r->sqlite->column_text(d->statement, (int)column);
    size_t size = (size_t)r->sqlite->column_bytes(d->statement, (int)column);
    return size && n_valid(r, data, size) ? n_piece(r, data, size) : "";
}
N_OP(const char *) n_op_db_hex(n_ops *r, long long id, long long column) {
    n_database *d = n_running(r, id);
    n_bytes copy = {NULL, 0, 0};
    if (!d) return "";
    const char *data = (const char *)r->sqlite->column_blob(d->statement, (int)column);
    n_add(r, &copy, data, (size_t)r->sqlite->column_bytes(d->statement, (int)column));
    return n_hex(r, &copy);
}
N_OP(long long) n_op_db_int(n_ops *r, long long id, long long column) {
    n_database *d = n_running(r, id);
    return d ? r->sqlite->column_int64(d->statement, (int)column) : 0;
}
N_OP(double) n_op_db_decimal(n_ops *r, long long id, long long column) {
    n_database *d = n_running(r, id);
    return d ? r->sqlite->column_double(d->statement, (int)column) : 0;
}
// Finish the statement and give the number of rows it changed.
N_OP(long long) n_op_db_end(n_ops *r, long long id) {
    n_database *d = n_running(r, id);
    if (!d) return 0;
    n_end_statement(r, d);
    // Statements that change no rows leave the old number in place.
    return r->sqlite->total_changes(d->handle) == d->before ? 0 : r->sqlite->changes(d->handle);
}
N_OP(long long) n_op_db_last_id(n_ops *r, long long id) {
    n_database *d = n_database_at(r, id);
    return d ? r->sqlite->last_insert_rowid(d->handle) : 0;
}
)NAVE";
}
