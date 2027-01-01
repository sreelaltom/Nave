import re
import sqlite3
from contextlib import contextmanager
from dataclasses import dataclass, replace


COLUMNS = "id, title, done, priority, version"
TAG_PATTERN = re.compile(r"[a-z0-9-]{1,20}")
UPPER_TO_LOWER = {code: code + 32 for code in range(ord("A"), ord("Z") + 1)}


@dataclass(frozen=True)
class Task:
    id: int
    title: str
    done: bool
    priority: int = 2
    version: int = 1
    tags: tuple = ()


def ascii_lower(text):
    """Lowers the letters A to Z only, and leaves every other character as it is."""
    return text.translate(UPPER_TO_LOWER)


def is_integer(value):
    return isinstance(value, int) and not isinstance(value, bool)


def open_database(path):
    """Opens the database and creates or upgrades the tables."""
    database = sqlite3.connect(path, isolation_level=None, timeout=5)
    database.execute("PRAGMA foreign_keys = ON")
    database.create_function("ascii_lower", 1, ascii_lower)
    columns = (
        "id INTEGER PRIMARY KEY AUTOINCREMENT, title TEXT NOT NULL, done INTEGER NOT NULL DEFAULT 0, "
        "priority INTEGER NOT NULL DEFAULT 2, version INTEGER NOT NULL DEFAULT 1"
    )
    database.execute(f"CREATE TABLE IF NOT EXISTS tasks ({columns})")
    existing = {row[1] for row in database.execute("PRAGMA table_info(tasks)")}
    if "priority" not in existing:
        database.execute("ALTER TABLE tasks ADD COLUMN priority INTEGER NOT NULL DEFAULT 2")
    if "version" not in existing:
        database.execute("ALTER TABLE tasks ADD COLUMN version INTEGER NOT NULL DEFAULT 1")
    database.execute(
        "CREATE TABLE IF NOT EXISTS task_tags ("
        "task_id INTEGER NOT NULL REFERENCES tasks(id) ON DELETE CASCADE, "
        "tag TEXT NOT NULL, PRIMARY KEY (task_id, tag))"
    )
    database.execute("CREATE INDEX IF NOT EXISTS task_tags_by_tag ON task_tags (tag)")
    return database


@contextmanager
def transaction(database):
    database.execute("BEGIN IMMEDIATE")
    try:
        yield
    except BaseException:
        database.execute("ROLLBACK")
        raise
    database.execute("COMMIT")


def to_task(row):
    return Task(row[0], row[1], bool(row[2]), row[3], row[4])


def attach_tags(database, tasks):
    """Gives each task its sorted tags, with one query."""
    if not tasks:
        return []
    marks = ", ".join("?" * len(tasks))
    rows = database.execute(
        f"SELECT task_id, tag FROM task_tags WHERE task_id IN ({marks}) ORDER BY tag",
        [task.id for task in tasks],
    )
    by_task = {}
    for task_id, tag in rows:
        by_task.setdefault(task_id, []).append(tag)
    return [replace(task, tags=tuple(by_task.get(task.id, ()))) for task in tasks]


def matching(done, search, tag):
    """The SQL condition and its values for the filters of a task list."""
    conditions, values = [], []
    if done is not None:
        conditions.append("done = ?")
        values.append(done)
    if search:
        conditions.append("instr(ascii_lower(title), ?) > 0")
        values.append(ascii_lower(search))
    if tag is not None:
        conditions.append("id IN (SELECT task_id FROM task_tags WHERE tag = ?)")
        values.append(tag)
    where = "WHERE " + " AND ".join(conditions) if conditions else ""
    return where, values


def list_tasks(database, done=None, search=None, tag=None, limit=None, offset=0):
    """Gives one page of the matching tasks, and the number of all matching tasks."""
    where, values = matching(done, search, tag)
    total = database.execute(f"SELECT COUNT(*) FROM tasks {where}", values).fetchone()[0]
    sql = f"SELECT {COLUMNS} FROM tasks {where} ORDER BY id"
    if limit is not None:
        sql += " LIMIT ? OFFSET ?"
        values = [*values, limit, offset]
    rows = database.execute(sql, values).fetchall()
    return attach_tags(database, [to_task(row) for row in rows]), total


def find(database, id):
    """One task, or None when there is none with this id."""
    row = database.execute(f"SELECT {COLUMNS} FROM tasks WHERE id = ?", (id,)).fetchone()
    return attach_tags(database, [to_task(row)])[0] if row else None


def write(database, task):
    """Stores the fields and the tags of a task that already exists. Runs inside a transaction."""
    database.execute(
        "UPDATE tasks SET title = ?, done = ?, priority = ?, version = ? WHERE id = ?",
        (task.title, task.done, task.priority, task.version, task.id),
    )
    database.execute("DELETE FROM task_tags WHERE task_id = ?", (task.id,))
    database.executemany(
        "INSERT INTO task_tags (task_id, tag) VALUES (?, ?)", [(task.id, tag) for tag in task.tags]
    )


def add(database, task):
    """Stores a new task and gives its id."""
    with transaction(database):
        cursor = database.execute(
            "INSERT INTO tasks (title, done, priority, version) VALUES (?, ?, ?, ?)",
            (task.title, task.done, task.priority, task.version),
        )
        id = cursor.lastrowid
        write(database, replace(task, id=id))
    return id


def save(database, task):
    with transaction(database):
        write(database, task)


def complete(database, tasks):
    """Stores several tasks together, all or none."""
    with transaction(database):
        for task in tasks:
            write(database, task)


def remove(database, id):
    database.execute("DELETE FROM tasks WHERE id = ?", (id,))


def statistics(database):
    total, done = database.execute("SELECT COUNT(*), COALESCE(SUM(done), 0) FROM tasks").fetchone()
    by_priority = {"1": 0, "2": 0, "3": 0}
    for priority, count in database.execute("SELECT priority, COUNT(*) FROM tasks GROUP BY priority"):
        by_priority[str(priority)] = count
    tags = dict(database.execute("SELECT tag, COUNT(*) FROM task_tags GROUP BY tag"))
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
    if not is_integer(priority) or not 1 <= priority <= 3:
        raise ValueError("priority must be 1, 2 or 3")
    return priority


def check_tags(tags):
    """Checks a list of tags, and gives them sorted, without duplicates."""
    if not isinstance(tags, list):
        raise ValueError("tags must be a list of texts")
    unique = set()
    for tag in tags:
        if not isinstance(tag, str) or not TAG_PATTERN.fullmatch(tag):
            raise ValueError("each tag must have 1 to 20 characters from a to z, 0 to 9 and -")
        unique.add(tag)
    if len(unique) > 10:
        raise ValueError("a task has at most 10 tags")
    return tuple(sorted(unique))
