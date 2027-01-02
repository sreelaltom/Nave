"""Sales of @category@ and the commission of its manager. The argument is the last day to include, or empty."""
from core import dates, find, layout, numbers, pricing, selection
from core.model import Customer, Data, Line, Order


def commission_for(line: Line, customer: Customer<<||, day: int>>) -> int:
    """The manager gets more for lines with at least @many@ pieces."""
    amount = pricing.line_total(line, customer<<||, day>>)
    if line.count >= @many@:
        return amount * @high@ // 100
    return amount * @low@ // 100


def matching(data: Data, order: Order) -> list[Line]:
    """Lines of an order with goods of this category."""
    return [line for line in order.lines if find.product_of(data, line.product).category == "@category@"]


def commissions(lines: list[Line], customer: Customer<<||, day: int>>) -> int:
    return sum(commission_for(line, customer<<||, day>>) for line in lines)


def report(data: Data, argument: str) -> str:
    last = dates.day(argument)
    rows = [layout.title("Sales of @category@ with commission")]
    sales = commission = count = 0
    for order in data.orders:
        if selection.sold(order) and (last == 0 or order.day <= last):
            customer = find.customer_of(data, order.customer)
            lines = matching(data, order)
            sales += sum(pricing.line_total(line, customer<<||, order.day>>) for line in lines)
            count += len(lines)
            commission += commissions(lines, customer<<||, order.day>>)
    rows.append(layout.row("Lines", str(count)))
    rows.append(layout.row("Sales", layout.money(sales)))
    rows.append(layout.row("Commission", layout.money(commission)))
    rows.append(layout.row("Commission in percent", str(numbers.share(commission, sales))))
    return layout.page(rows)
