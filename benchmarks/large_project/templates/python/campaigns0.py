"""The campaign @Name@ for @category@. The argument is its cost in cents."""
from core import dates, find, layout, numbers, pricing, selection
from core.model import Customer, Data, Line, Order


def running(day: int) -> bool:
    return dates.between(day, dates.day("@first@"), dates.day("@last@"))


def counts(data: Data, line: Line, customer: Customer<<||, day: int>>) -> bool:
    """Lines that the campaign can have caused."""
    if find.product_of(data, line.product).category != "@category@":
        return False
    return pricing.line_total(line, customer<<||, day>>) >= @least@ and customer.group != "@without@"


def won_with(data: Data, order: Order) -> int:
    customer = find.customer_of(data, order.customer)
    won = 0
    for line in order.lines:
        if counts(data, line, customer<<||, order.day>>):
            won += pricing.line_total(line, customer<<||, order.day>>)
    return won


def report(data: Data, argument: str) -> str:
    cost = numbers.int_or(argument, @cost@)
    rows = [layout.title("Campaign @Name@")]
    orders = during = before = 0
    for order in data.orders:
        if not selection.sold(order):
            continue
        won = won_with(data, order)
        if running(order.day):
            during += won
            if won > 0:
                orders += 1
                rows.append(layout.row(f"{dates.show(order.day)} order {order.id}", layout.money(won)))
        elif running(order.day + 28):
            before += won
    rows.append(layout.row("Orders", str(orders)))
    rows.append(layout.row("Sales", layout.money(during)))
    rows.append(layout.row("Sales 4 weeks earlier", layout.money(before)))
    rows.append(layout.row("Margin after cost", layout.money(during * @margin@ // 100 - cost)))
    return layout.page(rows)
