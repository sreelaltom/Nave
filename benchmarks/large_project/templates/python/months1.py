"""Sales in @Month@ in three parts of the month. The argument is a country, or empty for all."""
from dataclasses import dataclass

from core import dates, find, layout, numbers, pricing
from core.model import Data


@dataclass(frozen=True)
class Part:
    label: str
    first: int
    last: int


def parts() -> list[Part]:
    start = dates.day("@first@")
    return [
        Part("Days 1 to 10", start, start + 9),
        Part("Days 11 to 20", start + 10, start + 19),
        Part("Days 21 to the end", start + 20, dates.day("@last@")),
    ]


def income_of(data: Data, part: Part, country: str) -> int:
    income = 0
    for order in data.orders:
        customer = find.customer_of(data, order.customer)
        counts = order.status == "open" or order.status == "sent"
        if counts and dates.between(order.day, part.first, part.last) and country in ("", customer.country):
            income += pricing.order_total(order, customer)
    return income


def received_in(data: Data, part: Part, country: str) -> int:
    """Money that was paid for orders of a part, whatever their state."""
    received = 0
    for order in data.orders:
        if dates.between(order.day, part.first, part.last) and country in ("", find.customer_of(data, order.customer).country):
            received += order.paid
    return received


def report(data: Data, argument: str) -> str:
    rows = [layout.title("Sales in @Month@ by part")]
    income = received = 0
    for part in parts():
        own = income_of(data, part, argument)
        rows.append(layout.row(part.label, layout.money(own)))
        income += own
        received += received_in(data, part, argument)
    rows.append(layout.row("Sales", layout.money(income)))
    rows.append(layout.row("Received", layout.money(received)))
    rows.append(layout.row("Tax reserve", layout.money(pricing.tax_of(income, @tax@))))
    if numbers.share(received, income) < @alarm@:
        rows.append("Less than @alarm@ percent was paid")
    return layout.page(rows)
