"""@Purpose@ The argument is the first order number to check."""
from core import dates, find, layout, numbers, pricing, selection
from core.model import Customer, Data, Order


def weight_of(data: Data, order: Order) -> int:
    return sum(line.count * find.product_of(data, line.product).weight for line in order.lines)


def suspect(data: Data, order: Order, customer: Customer) -> bool:
@pythoncheck@


def note(data: Data, order: Order, customer: Customer) -> str:
    amount = layout.money(pricing.order_total(order, customer))
    return f"{customer.name}, {weight_of(data, order)} g, {amount}"


def report(data: Data, argument: str) -> str:
    first = numbers.int_or(argument, 0)
    rows = [layout.title("Check: @title@")]
    found = checked = 0
    for order in data.orders:
        if order.id < first:
            continue
        customer = find.customer_of(data, order.customer)
        checked += 1
        if suspect(data, order, customer):
            found += 1
            rows.append(f"{dates.show(order.day)} {order.id} {note(data, order, customer)}")
    rows.append(layout.row("Checked", str(checked)))
    rows.append(layout.row("Found", str(found)))
    return layout.page(rows)
