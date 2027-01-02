def money(cents: int) -> str:
    """An amount in cents such as 1234 as 12.34."""
    if cents < 0:
        return "-" + money(-cents)
    return f"{cents // 100}.{cents % 100:02}"


def title(text: str) -> str:
    return text + "\n" + "=" * len(text)


def row(label: str, value: str) -> str:
    """A label and a value in two columns."""
    return label.ljust(32) + value.rjust(14)


def page(rows: list[str]) -> str:
    return "\n".join(rows)
