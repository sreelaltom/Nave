"""The @title@ as text with separators. The argument is the largest number of rows, or empty for all."""
from core import dates, find, numbers, pricing
from core.model import Data, @Record@

HEADER = "@header@"


def cell(value: str) -> str:
    """Quotes a text that holds the separator."""
    if ";" in value or '"' in value:
        return '"' + value.replace('"', '""') + '"'
    return value


def row_of(data: Data, item: @Record@) -> str:
@pythonrow@


def report(data: Data, argument: str) -> str:
    limit = numbers.int_or(argument, len(data.@list@))
    rows = [row_of(data, item) for item in data.@list@[:max(limit, 0)]]
    return "\n".join([HEADER, *rows])
