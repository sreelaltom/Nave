"""Sales in @Month@ against a target. The argument is a customer group, or empty for all."""
from core import dates, find, layout, numbers, pricing, selection
from core.model import Data, Order


def in_month(order: Order) -> bool:
    return selection.sold(order) and dates.between(order.day, dates.day("@first@"), dates.day("@last@"))


def largest_of(data: Data, orders: list[Order]) -> int:
    return max((pricing.order_total(order, find.customer_of(data, order.customer)) for order in orders), default=0)


def points_for(total: int) -> int:
    """Orders above @big@ cents count @weight@ times towards the target."""
    return total * @weight@ if total > @big@ else total


def report(data: Data, argument: str) -> str:
    orders = []
    sales = points = still_open = 0
    for order in data.orders:
        customer = find.customer_of(data, order.customer)
        if in_month(order) and argument in ("", customer.group):
            total = pricing.order_total(order, customer)
            orders.append(order)
            sales += total
            points += points_for(total)
            if order.status == "open":
                still_open += 1
    rows = [layout.title("Sales in @Month@")]
    rows.append(layout.row("Orders", str(len(orders))))
    rows.append(layout.row("Still open", str(still_open)))
    rows.append(layout.row("Sales", layout.money(sales)))
    rows.append(layout.row("Largest order", layout.money(largest_of(data, orders))))
    if orders:
        rows.append(layout.row("Average", layout.money(sales // len(orders))))
    rows.append(layout.row("Target in percent", str(numbers.share(points, @target@))))
    return layout.page(rows)
