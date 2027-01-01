import sqlite3
from dataclasses import dataclass


@dataclass(frozen=True)
class Task:
    id: int
    title: str
    done: bool


def open_database(path):
    """Opens the database and creates the table when it is missing."""
    database = sqlite3.connect(path, isolation_level=None, timeout=5)
    database.execute("PRAGMA foreign_keys = ON")
    columns = "id INTEGER PRIMARY KEY AUTOINCREMENT, title TEXT NOT NULL, done INTEGER NOT NULL DEFAULT 0"
    database.execute(f"CREATE TABLE IF NOT EXISTS tasks ({columns})")
    return database


def to_task(row):
    return Task(row[0], row[1], bool(row[2]))


def all_tasks(database):
    return [to_task(row) for row in database.execute("SELECT id, title, done FROM tasks ORDER BY id")]


def with_state(database, done):
    rows = database.execute("SELECT id, title, done FROM tasks WHERE done = ? ORDER BY id", (done,))
    return [to_task(row) for row in rows]


def find(database, id):
    """One task, or None when there is none with this id."""
    row = database.execute("SELECT id, title, done FROM tasks WHERE id = ?", (id,)).fetchone()
    return to_task(row) if row else None


def add(database, title):
    """Gives the id of the new task."""
    return database.execute("INSERT INTO tasks (title) VALUES (?)", (title,)).lastrowid


def update(database, task):
    """Stores the title and state of a task."""
    database.execute("UPDATE tasks SET title = ?, done = ? WHERE id = ?", (task.title, task.done, task.id))


def remove(database, id):
    database.execute("DELETE FROM tasks WHERE id = ?", (id,))


def show_task(task):
    return {"id": task.id, "title": task.title, "done": task.done}


def check_title(title):
    """Checks a title that a client sent, and gives it without outer spaces."""
    if not isinstance(title, str):
        raise ValueError("title must be a text")
    title = title.strip()
    if not 1 <= len(title) <= 200:
        raise ValueError("title must have 1 to 200 characters")
    return title
