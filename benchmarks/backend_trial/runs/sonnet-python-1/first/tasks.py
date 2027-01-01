import contextlib
import re
import sqlite3
from dataclasses import dataclass

# The largest integer that SQLite can hold.
LARGEST = 2**63 - 1


@dataclass(frozen=True)
class Task:
    id: int
    title: str
    done: bool
    priority: int = 2
    tags: tuple = ()  # In ascending order, without duplicates.
    version: int = 1


@contextlib.contextmanager
def transaction(database, mode="DEFERRED"):
    """Makes the statements inside happen together or not at all."""
    database.execute("BEGIN " + mode)
    try:
        yield
        database.execute("COMMIT")
    finally:
        if database.in_transaction:
            database.execute("ROLLBACK")


def open_database(path):
    """Opens the database, creates missing tables and adds columns that an older version did not have."""
    database = sqlite3.connect(path, isolation_level=None, timeout=5)
    database.execute("PRAGMA foreign_keys = ON")
    with transaction(database, "IMMEDIATE"):
        columns = "id INTEGER PRIMARY KEY AUTOINCREMENT, title TEXT NOT NULL, done INTEGER NOT NULL DEFAULT 0"
        database.execute(f"CREATE TABLE IF NOT EXISTS tasks ({columns})")
        present = {row[1] for row in database.execute("PRAGMA table_info(tasks)")}
        for name, default in (("priority", 2), ("version", 1)):
            if name not in present:
                database.execute(f"ALTER TABLE tasks ADD COLUMN {name} INTEGER NOT NULL DEFAULT {default}")
        columns = "task_id INTEGER NOT NULL REFERENCES tasks (id) ON DELETE CASCADE, tag TEXT NOT NULL"
        database.execute(f"CREATE TABLE IF NOT EXISTS tags ({columns}, PRIMARY KEY (task_id, tag))")
    return database


COLUMNS = "id, title, done, priority, version"


def to_task(database, row):
    id, title, done, priority, version = row
    rows = database.execute("SELECT tag FROM tags WHERE task_id = ? ORDER BY tag", (id,))
    return Task(id, title, bool(done), priority, tuple(tag for (tag,) in rows), version)


def select(database, done=None, text="", tag=None, limit=50, offset=0):
    """The tasks of one page that match all filters, and the number of matches on all pages."""
    conditions, values = [], []
    if done is not None:
        conditions.append("done = ?")
        values.append(done)
    if text:
        # lower() changes only the letters A to Z, and instr() has no wildcards.
        conditions.append("instr(lower(title), lower(?)) > 0")
        values.append(text)
    if tag is not None:
        conditions.append("EXISTS (SELECT 1 FROM tags WHERE task_id = tasks.id AND tag = ?)")
        values.append(tag)
    where = " WHERE " + " AND ".join(conditions) if conditions else ""
    total = database.execute("SELECT count(*) FROM tasks" + where, values).fetchone()[0]
    page = f"SELECT {COLUMNS} FROM tasks{where} ORDER BY id LIMIT ? OFFSET ?"
    rows = database.execute(page, [*values, limit, min(offset, LARGEST)]).fetchall()
    return [to_task(database, row) for row in rows], total


def find(database, id):
    """One task, or None when there is none with this id."""
    if not -LARGEST <= id <= LARGEST:
        return None
    row = database.execute(f"SELECT {COLUMNS} FROM tasks WHERE id = ?", (id,)).fetchone()
    return to_task(database, row) if row else None


def set_tags(database, id, tags):
    database.execute("DELETE FROM tags WHERE task_id = ?", (id,))
    database.executemany("INSERT INTO tags (task_id, tag) VALUES (?, ?)", [(id, tag) for tag in tags])


def add(database, title, priority, tags):
    """Gives the new task. Call it inside a transaction."""
    id = database.execute("INSERT INTO tasks (title, priority) VALUES (?, ?)", (title, priority)).lastrowid
    set_tags(database, id, tags)
    return Task(id, title, False, priority, tags)


def update(database, task):
    """Stores everything of a task. Call it inside a transaction."""
    statement = "UPDATE tasks SET title = ?, done = ?, priority = ?, version = ? WHERE id = ?"
    database.execute(statement, (task.title, task.done, task.priority, task.version, task.id))
    set_tags(database, task.id, task.tags)


def complete(database, ids):
    """Marks tasks as done and gives the number of tasks that were not done before."""
    statement = "UPDATE tasks SET done = 1, version = version + 1 WHERE id = ? AND done = 0"
    return sum(database.execute(statement, (id,)).rowcount for id in ids)


def remove(database, id):
    database.execute("DELETE FROM tasks WHERE id = ?", (id,))


def statistics(database):
    total, done = database.execute("SELECT count(*), coalesce(sum(done != 0), 0) FROM tasks").fetchone()
    by_priority = {"1": 0, "2": 0, "3": 0}
    for priority, count in database.execute("SELECT priority, count(*) FROM tasks GROUP BY priority"):
        by_priority[str(priority)] = count
    tags = dict(database.execute("SELECT tag, count(*) FROM tags GROUP BY tag ORDER BY tag"))
    return {"total": total, "done": done, "by_priority": by_priority, "tags": tags}


def show_task(task):
    return {
        "id": task.id,
        "title": task.title,
        "done": task.done,
        "priority": task.priority,
        "tags": list(task.tags),
        "version": task.version,
    }


def check_title(title):
    """Checks a title that a client sent, and gives it without outer spaces."""
    if not isinstance(title, str):
        raise ValueError("title must be a text")
    title = title.strip()
    if not 1 <= len(title) <= 200:
        raise ValueError("title must have 1 to 200 characters")
    return title


def check_done(done):
    if not isinstance(done, bool):
        raise ValueError("done must be true or false")
    return done


def check_priority(priority):
    # type() and not isinstance(), as true is an int too.
    if type(priority) is not int or not 1 <= priority <= 3:
        raise ValueError("priority must be 1, 2 or 3")
    return priority


def check_tags(tags):
    """Checks the tags that a client sent, and gives them in order without duplicates."""
    if not isinstance(tags, list) or not all(isinstance(tag, str) and re.fullmatch(r"[a-z0-9-]{1,20}", tag) for tag in tags):
        raise ValueError("tags must be a list of texts with 1 to 20 characters from a-z, 0-9 and -")
    tags = tuple(sorted(set(tags)))
    if len(tags) > 10:
        raise ValueError("a task can have at most 10 tags")
    return tags
