import contextlib
import re
import sqlite3
from dataclasses import dataclass

LARGEST_INTEGER = 2**63 - 1  # The largest that the database holds.


@dataclass(frozen=True)
class Task:
    id: int
    title: str
    done: bool
    priority: int = 2
    tags: tuple = ()  # In ascending order, without duplicates.
    version: int = 1


@contextlib.contextmanager
def transaction(database, writes=True):
    """All the statements inside take effect together, or not at all."""
    database.execute("BEGIN IMMEDIATE" if writes else "BEGIN")
    try:
        yield
        database.execute("COMMIT")
    finally:
        if database.in_transaction:
            database.execute("ROLLBACK")


def open_database(path):
    """Opens the database, creates the tables when missing and adds the columns that an old file lacks."""
    database = sqlite3.connect(path, isolation_level=None, timeout=5)
    database.execute("PRAGMA foreign_keys = ON")
    columns = "id INTEGER PRIMARY KEY AUTOINCREMENT, title TEXT NOT NULL, done INTEGER NOT NULL DEFAULT 0"
    with transaction(database):
        database.execute(f"CREATE TABLE IF NOT EXISTS tasks ({columns})")
        present = {row[1] for row in database.execute("PRAGMA table_info(tasks)")}
        for name, default in (("priority", 2), ("version", 1)):
            if name not in present:
                database.execute(f"ALTER TABLE tasks ADD COLUMN {name} INTEGER NOT NULL DEFAULT {default}")
        database.execute(
            "CREATE TABLE IF NOT EXISTS tags ("
            "task_id INTEGER NOT NULL REFERENCES tasks (id) ON DELETE CASCADE, "
            "tag TEXT NOT NULL, PRIMARY KEY (task_id, tag))"
        )
    return database


SELECT = "SELECT id, title, done, priority, version FROM tasks"


def to_task(database, row):
    id, title, done, priority, version = row
    tags = database.execute("SELECT tag FROM tags WHERE task_id = ? ORDER BY tag", (id,))
    return Task(id, title, bool(done), priority, tuple(tag for (tag,) in tags), version)


def matching(database, done=None, text="", tag=None, limit=50, offset=0):
    """One page of the tasks that pass all filters, and the number of all that pass."""
    conditions, values = [], []
    if done is not None:
        conditions.append("done = ?")
        values.append(done)
    if text:
        # lower() of SQLite changes only the letters A to Z, and instr() has no wildcards.
        conditions.append("instr(lower(title), lower(?)) > 0")
        values.append(text)
    if tag is not None:
        conditions.append("EXISTS (SELECT 1 FROM tags WHERE task_id = tasks.id AND tag = ?)")
        values.append(tag)
    where = " WHERE " + " AND ".join(conditions) if conditions else ""
    with transaction(database, writes=False):
        total = database.execute("SELECT COUNT(*) FROM tasks" + where, values).fetchone()[0]
        page = (limit, min(offset, LARGEST_INTEGER))
        rows = database.execute(f"{SELECT}{where} ORDER BY id LIMIT ? OFFSET ?", (*values, *page)).fetchall()
        return [to_task(database, row) for row in rows], total


def find(database, id):
    """One task, or None when there is none with this id."""
    if not -LARGEST_INTEGER - 1 <= id <= LARGEST_INTEGER:
        return None
    row = database.execute(SELECT + " WHERE id = ?", (id,)).fetchone()
    return to_task(database, row) if row else None


def set_tags(database, id, tags):
    database.execute("DELETE FROM tags WHERE task_id = ?", (id,))
    database.executemany("INSERT INTO tags (task_id, tag) VALUES (?, ?)", [(id, tag) for tag in tags])


def add(database, title, priority, tags):
    """Gives the id of the new task. Call it inside a transaction."""
    statement = "INSERT INTO tasks (title, priority) VALUES (?, ?)"
    id = database.execute(statement, (title, priority)).lastrowid
    set_tags(database, id, tags)
    return id


def update(database, task):
    """Stores everything about a task. Call it inside a transaction."""
    database.execute(
        "UPDATE tasks SET title = ?, done = ?, priority = ?, version = ? WHERE id = ?",
        (task.title, task.done, task.priority, task.version, task.id),
    )
    set_tags(database, task.id, task.tags)


def complete(database, ids):
    """Marks tasks as done and gives how many were not. Call it inside a transaction."""
    statement = "UPDATE tasks SET done = 1, version = version + 1 WHERE id = ? AND done = 0"
    return sum(database.execute(statement, (id,)).rowcount for id in ids)


def remove(database, id):
    database.execute("DELETE FROM tasks WHERE id = ?", (id,))  # Its tags go with it.


def statistics(database):
    with transaction(database, writes=False):
        total, done = database.execute("SELECT COUNT(*), COALESCE(SUM(done), 0) FROM tasks").fetchone()
        by_priority = {"1": 0, "2": 0, "3": 0}
        for priority, count in database.execute("SELECT priority, COUNT(*) FROM tasks GROUP BY priority"):
            by_priority[str(priority)] = count
        tags = dict(database.execute("SELECT tag, COUNT(*) FROM tags GROUP BY tag ORDER BY tag"))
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


def check_priority(priority):
    # type() rather than isinstance(), as true is an int to Python.
    if type(priority) is not int or not 1 <= priority <= 3:
        raise ValueError("priority must be 1, 2 or 3")
    return priority


def check_tags(tags):
    """Checks tags that a client sent, and gives them sorted and without duplicates."""
    if not isinstance(tags, list) or not all(isinstance(tag, str) and re.fullmatch(r"[a-z0-9-]{1,20}", tag) for tag in tags):
        raise ValueError("tags must be a list of texts with 1 to 20 characters from a to z, 0 to 9 and -")
    unique = tuple(sorted(set(tags)))
    if len(unique) > 10:
        raise ValueError("a task has at most 10 tags")
    return unique
