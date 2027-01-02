from dataclasses import dataclass


@dataclass(frozen=True)
class Entry:
    name: str
    amount: int


def sort(entries: list[Entry]) -> list[Entry]:
    """The entries with the largest amount first. Equal ones keep their order."""
    return sorted(entries, key=lambda entry: -entry.amount)


def top(entries: list[Entry], count: int) -> list[Entry]:
    """At most count entries from the start."""
    return sort(entries)[:max(count, 0)]
