import datetime

START = datetime.date(1970, 1, 1)


def day(value: str) -> int:
    """The day number of a text such as 2026-01-31, or 0 when it is not a date."""
    try:
        return (datetime.date.fromisoformat(value) - START).days
    except ValueError:
        return 0


def show(number: int) -> str:
    """A day number as a text such as 2026-01-31."""
    return (START + datetime.timedelta(days=number)).isoformat()


def between(number: int, first: int, last: int) -> bool:
    return first <= number <= last
