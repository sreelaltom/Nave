import re
import sqlite3
import string
from contextlib import contextmanager
from dataclasses import dataclass, replace

TAG_PATTERN = re.compile(r"[a-z0-9-]{1,20}")
COLUMNS = "id, title, done, priority, version"
# Columns that a database made by an older version does not have yet.
NEW_COLUMNS = {"priority": "INTEGER NOT NULL DEFAULT 2", "version": "INTEGER NOT NULL DEFAULT 1"}
INT64_LOW, INT64_HIGH = -(2**63), 2**63 - 1
_TO_LOWER = str.maketrans(string.ascii_uppercase, string.ascii_lowercase)


@dataclass(frozen=True)
class Task:
    id: int
    title: str
    done: bool
    priority: int
    version: int
    tags: tuple


def ascii_lower(text):
    """Makes the letters A to Z small and leaves every other character as it is."""
    return text.translate(_TO_LOWER)


def open_database(path):
    """Opens the database, creates the tables when they are missing and adds the columns of an older version."""
    database = sqlite3.connect(path, isolation_level=None, timeout=5)
    database.create_function("ascii_lower", 1, ascii_lower, deterministic=True)
    database.execute("PRAGMA foreign_keys = ON")
    database.execute("CREATE TABLE IF NOT EXISTS tasks (id INTEGER PRIMARY KEY AUTOINCREMENT, title TEXT NOT NULL, done INTEGER NOT NULL DEFAULT 0)")
    existing = {row[1] for row in database.execute("PRAGMA table_info(tasks)")}
    for name, definition in NEW_COLUMNS.items():
        if name not in existing:
            database.execute(f"ALTER TABLE tasks ADD COLUMN {name} {definition}")
    database.execute(
        "CREATE TABLE IF NOT EXISTS tags (task_id INTEGER NOT NULL REFERENCES tasks(id) ON DELETE CASCADE, "
        "tag TEXT NOT NULL, PRIMARY KEY (task_id, tag))"
    )
    database.execute("CREATE INDEX IF NOT EXISTS tags_by_name ON tags (tag)")
    return database


@contextmanager
def transaction(database):
    """Runs the statements of the block as one change: all of them, or none when an error comes."""
    database.execute("BEGIN IMMEDIATE")
    try:
        yield database
    except BaseException:
        database.execute("ROLLBACK")
        raise
    database.execute("COMMIT")


def to_task(row):
    return Task(row[0], row[1], bool(row[2]), row[3], row[4], ())


def with_tags(database, tasks):
    """The same tasks, each with its tags in ascending order."""
    if not tasks:
        return []
    marks = ",".join("?" * len(tasks))
    tags = {}
    rows = database.execute(
        f"SELECT task_id, tag FROM tags WHERE task_id IN ({marks}) ORDER BY tag", [task.id for task in tasks]
    )
    for task_id, tag in rows:
        tags.setdefault(task_id, []).append(tag)
    return [replace(task, tags=tuple(tags.get(task.id, ()))) for task in tasks]


def search(database, done=None, text=None, tag=None, limit=None, offset=None):
    """The tasks that match all the given filters, one page of them, and the number of all matching tasks."""
    conditions, values = [], []
    if done is not None:
        conditions.append("done = ?")
        values.append(int(done))
    if text:
        conditions.append("instr(ascii_lower(title), ?) > 0")
        values.append(ascii_lower(text))
    if tag is not None:
        conditions.append("id IN (SELECT task_id FROM tags WHERE tag = ?)")
        values.append(tag)
    where = " WHERE " + " AND ".join(conditions) if conditions else ""
    total = database.execute("SELECT COUNT(*) FROM tasks" + where, values).fetchone()[0]
    rows = database.execute(
        f"SELECT {COLUMNS} FROM tasks{where} ORDER BY id LIMIT ? OFFSET ?", [*values, limit, offset]
    ).fetchall()
    return with_tags(database, [to_task(row) for row in rows]), total


def find(database, id):
    """One task, or None when there is none with this id."""
    row = database.execute(f"SELECT {COLUMNS} FROM tasks WHERE id = ?", (id,)).fetchone()
    return with_tags(database, [to_task(row)])[0] if row else None


def add(database, title, priority, tags):
    """Gives the id of the new task."""
    with transaction(database):
        id = database.execute("INSERT INTO tasks (title, priority) VALUES (?, ?)", (title, priority)).lastrowid
        database.executemany("INSERT INTO tags (task_id, tag) VALUES (?, ?)", [(id, tag) for tag in tags])
    return id


def update(database, task):
    """Stores all fields of a task, and its tags in place of the old ones."""
    with transaction(database):
        database.execute(
            "UPDATE tasks SET title = ?, done = ?, priority = ?, version = ? WHERE id = ?",
            (task.title, task.done, task.priority, task.version, task.id),
        )
        database.execute("DELETE FROM tags WHERE task_id = ?", (task.id,))
        database.executemany("INSERT INTO tags (task_id, tag) VALUES (?, ?)", [(task.id, tag) for tag in task.tags])


def remove(database, id):
    """Deletes the task and its tags."""
    database.execute("DELETE FROM tasks WHERE id = ?", (id,))


def complete(database, ids):
    """Marks the tasks as done. Gives how many were not done before, or None when an id has no task (then nothing changes)."""
    unique = sorted(set(ids))
    if any(not INT64_LOW <= id <= INT64_HIGH for id in unique):
        return None
    marks = ",".join("?" * len(unique))
    with transaction(database):
        found = database.execute(f"SELECT COUNT(*) FROM tasks WHERE id IN ({marks})", unique).fetchone()[0]
        if found != len(unique):
            return None
        changed = database.execute(
            f"UPDATE tasks SET done = 1, version = version + 1 WHERE done = 0 AND id IN ({marks})", unique
        ).rowcount
    return changed


def stats(database):
    total, done = database.execute("SELECT COUNT(*), COALESCE(SUM(done), 0) FROM tasks").fetchone()
    by_priority = {str(level): 0 for level in (1, 2, 3)}
    for priority, count in database.execute("SELECT priority, COUNT(*) FROM tasks GROUP BY priority"):
        by_priority[str(priority)] = count
    tags = dict(database.execute("SELECT tag, COUNT(*) FROM tags GROUP BY tag"))
    return {"total": total, "done": done, "by_priority": by_priority, "tags": tags}


def show_task(task):
    return {
        "id": task.id,
        "title": task.title,
        "done": task.done,
        "priority": task.priority,
        "version": task.version,
        "tags": list(task.tags),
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
    if type(priority) is not int or not 1 <= priority <= 3:
        raise ValueError("priority must be 1, 2 or 3")
    return priority


def check_tags(tags):
    """Checks a list of tags that a client sent, and gives it without duplicates, in ascending order."""
    if not isinstance(tags, list):
        raise ValueError("tags must be a list of texts")
    for tag in tags:
        if not isinstance(tag, str) or not TAG_PATTERN.fullmatch(tag):
            raise ValueError("each tag must have 1 to 20 characters a to z, 0 to 9 or -")
    unique = tuple(sorted(set(tags)))
    if len(unique) > 10:
        raise ValueError("a task can have at most 10 tags")
    return unique
