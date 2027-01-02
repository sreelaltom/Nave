"""Sales to customers in @Country@, with the local tax. The argument is the smallest order to list, in cents."""
from core import find, layout, numbers, pricing, selection
from core.model import Customer, Data, Order


def is_local(data: Data, order: Order) -> bool:
    return selection.sold(order) and find.customer_of(data, order.customer).country == "@Country@"


def net_of(data: Data, order: Order) -> int:
    customer = find.customer_of(data, order.customer)
    return sum(pricing.line_total(line, customer<<||, order.day>>) for line in order.lines)


def tax_for(customer: Customer, net: int) -> int:
    """Small orders are free of tax here. Trade customers pay it themselves above @limit@ cents."""
    if net < @free@:
        return 0
    if customer.group == "trade" and net > @limit@:
        return 0
    return pricing.tax_of(net, @tax@)


def pieces_of(order: Order) -> int:
    return sum(line.count for line in order.lines)


def report(data: Data, argument: str) -> str:
    least = numbers.int_or(argument, 0)
    rows = [layout.title("Sales in @Country@")]
    count = pieces = sales = taxes = 0
    for order in data.orders:
        if not is_local(data, order):
            continue
        customer = find.customer_of(data, order.customer)
        net = net_of(data, order)
        tax = tax_for(customer, net)
        count += 1
        pieces += pieces_of(order)
        sales += net
        taxes += tax
        if net >= least:
            rows.append(layout.row(f"Order {order.id} {customer.name}", layout.money(net + tax)))
    rows.append(layout.row("Orders", str(count)))
    rows.append(layout.row("Pieces", str(pieces)))
    rows.append(layout.row("Sales", layout.money(sales)))
    rows.append(layout.row("Tax at @tax@ percent", layout.money(taxes)))
    return layout.page(rows)
