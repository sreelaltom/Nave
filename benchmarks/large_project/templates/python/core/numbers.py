def int_or(value: str, fallback: int) -> int:
    """The number in an argument of the command line, or the fallback when it is empty or not a number."""
    try:
        return int(value)
    except ValueError:
        return fallback


def share(part: int, whole: int) -> int:
    """part as a percentage of whole, rounded down. 0 when whole is 0."""
    return part * 100 // whole if whole else 0


def packs(amount: int, pack: int) -> int:
    """amount / pack for positive numbers, rounded up."""
    return (amount + pack - 1) // pack
