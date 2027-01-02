"""Customers in the segment @Name@. The argument is the day to look back from, or empty for 2026-12-31."""
from dataclasses import dataclass

from core import dates, layout, numbers, pricing, selection
from core.model import Customer, Data


@dataclass(frozen=True)
class Habits:
    orders: int
    spent: int
    latest: int


def habits_of(data: Data, customer: Customer, today: int) -> Habits:
    orders = spent = latest = 0
    for order in data.orders:
        if order.customer == customer.id and selection.sold(order) and order.day <= today:
            orders += 1
            spent += pricing.order_total(order, customer)
            latest = max(latest, order.day)
    return Habits(orders, spent, latest)


def score_of(habits: Habits, today: int) -> int:
    """Points for frequent, large and recent orders."""
    score = habits.orders * @often@ + habits.spent // @money@
    if habits.orders > 0 and today - habits.latest < @recent@:
        score += @bonus@
    return score


def belongs(customer: Customer, score: int) -> bool:
    return @least@ <= score < @most@ and customer.group != "@without@"


def report(data: Data, argument: str) -> str:
    today = dates.day(argument or "2026-12-31")
    rows = [layout.title("Customers in @Name@")]
    members = spent = 0
    for customer in data.customers:
        habits = habits_of(data, customer, today)
        score = score_of(habits, today)
        if belongs(customer, score):
            members += 1
            spent += habits.spent
            rows.append(layout.row(f"{customer.name}, {customer.city}", str(score)))
    rows.append(layout.row("Members", str(members)))
    rows.append(layout.row("Share in percent", str(numbers.share(members, len(data.customers)))))
    rows.append(layout.row("Spent", layout.money(spent)))
    return layout.page(rows)
