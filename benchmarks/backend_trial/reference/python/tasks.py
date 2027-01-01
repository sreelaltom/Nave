import contextlib
import re
import sqlite3
from dataclasses import dataclass


@dataclass(frozen=True)
class Task:
    id: int
    title: str
    done: bool = False
    priority: int = 2
    tags: tuple = ()
    version: int = 1


def open_database(path):
    """Opens the database, creates missing tables and adds missing columns."""
    database = sqlite3.connect(path, isolation_level=None, timeout=5)
    database.execute("PRAGMA foreign_keys = ON")
    columns = "id INTEGER PRIMARY KEY AUTOINCREMENT, title TEXT NOT NULL, done INTEGER NOT NULL DEFAULT 0"
    database.execute(f"CREATE TABLE IF NOT EXISTS tasks ({columns})")
    present = [row[1] for row in database.execute("PRAGMA table_info(tasks)")]
    for name, default in (("priority", 2), ("version", 1)):
        if name not in present:
            database.execute(f"ALTER TABLE tasks ADD COLUMN {name} INTEGER NOT NULL DEFAULT {default}")
    database.execute("CREATE TABLE IF NOT EXISTS tags (task INTEGER NOT NULL REFERENCES tasks (id) ON DELETE CASCADE, tag TEXT NOT NULL, PRIMARY KEY (task, tag))")
    return database


@contextlib.contextmanager
def transaction(database):
    database.execute("BEGIN IMMEDIATE")
    try:
        yield
    except BaseException:
        database.execute("ROLLBACK")
        raise
    database.execute("COMMIT")


def to_task(database, row):
    tags = tuple(tag for tag, in database.execute("SELECT tag FROM tags WHERE task = ? ORDER BY tag", (row[0],)))
    return Task(row[0], row[1], bool(row[2]), row[3], tags, row[4])


def select(database, done, q, tag, limit, offset):
    """One page of the matching tasks and the number of all of them. None does not filter."""
    condition = "(?1 IS NULL OR done = ?1) AND instr(lower(title), lower(?2)) > 0 AND (?3 IS NULL OR id IN (SELECT task FROM tags WHERE tag = ?3))"
    values = (done, q, tag)
    total = database.execute(f"SELECT count(*) FROM tasks WHERE {condition}", values).fetchone()[0]
    rows = database.execute(f"SELECT id, title, done, priority, version FROM tasks WHERE {condition} ORDER BY id LIMIT ?4 OFFSET ?5", (*values, limit, offset)).fetchall()
    return [to_task(database, row) for row in rows], total


def find(database, id):
    """One task, or None when there is none with this id."""
    row = database.execute("SELECT id, title, done, priority, version FROM tasks WHERE id = ?", (id,)).fetchone()
    return to_task(database, row) if row else None


def set_tags(database, task):
    database.execute("DELETE FROM tags WHERE task = ?", (task.id,))
    database.executemany("INSERT INTO tags VALUES (?, ?)", [(task.id, tag) for tag in task.tags])


def add(database, task):
    """Stores a new task and gives its id."""
    with transaction(database):
        id = database.execute("INSERT INTO tasks (title, priority) VALUES (?, ?)", (task.title, task.priority)).lastrowid
        database.executemany("INSERT INTO tags VALUES (?, ?)", [(id, tag) for tag in task.tags])
    return id


def update(database, task):
    with transaction(database):
        database.execute("UPDATE tasks SET title = ?, done = ?, priority = ?, version = ? WHERE id = ?", (task.title, task.done, task.priority, task.version, task.id))
        set_tags(database, task)


def complete(database, ids):
    """Gives the number of tasks changed, or None when one is missing."""
    with transaction(database):
        if any(find(database, id) is None for id in ids):
            return None
        return sum(database.execute("UPDATE tasks SET done = 1, version = version + 1 WHERE id = ? AND done = 0", (id,)).rowcount for id in ids)


def remove(database, id):
    database.execute("DELETE FROM tasks WHERE id = ?", (id,))


def statistics(database):
    total, done = database.execute("SELECT count(*), coalesce(sum(done), 0) FROM tasks").fetchone()
    priorities = {"1": 0, "2": 0, "3": 0}
    priorities.update((str(priority), count) for priority, count in database.execute("SELECT priority, count(*) FROM tasks GROUP BY priority"))
    return {"total": total, "done": done, "by_priority": priorities, "tags": dict(database.execute("SELECT tag, count(*) FROM tags GROUP BY tag"))}


def show_task(task):
    return {"id": task.id, "title": task.title, "done": task.done, "priority": task.priority, "tags": list(task.tags), "version": task.version}


def check_title(title):
    """Checks a title that a client sent, and gives it without outer spaces."""
    if not isinstance(title, str):
        raise ValueError("title must be a text")
    title = title.strip()
    if not 1 <= len(title) <= 200:
        raise ValueError("title must have 1 to 200 characters")
    return title


def check_priority(priority):
    if type(priority) is not int or not 1 <= priority <= 3:
        raise ValueError("priority must be 1, 2 or 3")
    return priority


def check_tags(tags):
    if not isinstance(tags, list) or not all(isinstance(tag, str) and re.fullmatch("[a-z0-9-]{1,20}", tag) for tag in tags):
        raise ValueError("tags must be a list of texts with 1 to 20 characters from a to z, 0 to 9 and -")
    if len(set(tags)) > 10:
        raise ValueError("a task has at most 10 tags")
    return tuple(sorted(set(tags)))
