"""What the planned campaign @Name@ would change. The argument is the price cut in percent."""
from dataclasses import replace

from core import dates, find, layout, numbers, pricing, selection
from core.model import Customer, Data, Line


def changed(line: Line, cut: int) -> Line:
    """The same line with a lower price and more pieces, as one more in @extra@ is expected."""
    return replace(line, count=line.count + line.count // @extra@, price=line.price - line.price * cut // 100)


def gain_with(line: Line, customer: Customer, <<||day: int, >>cut: int) -> int:
    return pricing.line_total(changed(line, cut), customer<<||, day>>) - pricing.line_total(line, customer<<||, day>>)


def gain_of(data: Data, lines: list[Line], buyer: int, <<||day: int, >>cut: int) -> int:
    customer = find.customer_of(data, buyer)
    gain = 0
    for line in lines:
        if find.product_of(data, line.product).category == "@category@":
            gain += gain_with(line, customer, <<||day, >>cut)
    return gain


def report(data: Data, argument: str) -> str:
    cut = numbers.int_or(argument, @cut@)
    first = dates.day("@first@")
    last = dates.day("@last@")
    rows = [layout.title(f"Plan @Name@ with {cut} percent off")]
    gain = orders = 0
    for order in data.orders:
        if selection.sold(order) and dates.between(order.day, first, last):
            own = gain_of(data, order.lines, order.customer, <<||order.day, >>cut)
            if own != 0:
                orders += 1
                rows.append(layout.row(f"Order {order.id}", layout.money(own)))
            gain += own
    rows.append(layout.row("Orders", str(orders)))
    rows.append(layout.row("Change in sales", layout.money(gain)))
    rows.append(layout.row("After printing costs", layout.money(gain - @cost@)))
    return layout.page(rows)
