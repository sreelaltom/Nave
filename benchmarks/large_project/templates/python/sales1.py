"""Sales to customers in @Country@, where some goods have a reduced tax. The argument is a city, or empty for all."""
from dataclasses import dataclass

from core import find, layout, numbers, pricing, selection
from core.model import Customer, Data, Line, Product


def rate_of(product: Product) -> int:
    return @reduced@ if product.category == "@category@" else @tax@


@dataclass(frozen=True)
class Amounts:
    """Net amount and tax of one line."""
    net: int
    tax: int


def line_amounts(data: Data, line: Line, customer: Customer<<||, day: int>>) -> Amounts:
    net = pricing.line_total(line, customer<<||, day>>)
    rate = rate_of(find.product_of(data, line.product))
    return Amounts(net, pricing.tax_of(net, rate))


def sum_of(data: Data, lines: list[Line], customer: Customer<<||, day: int>>) -> Amounts:
    amounts = [line_amounts(data, line, customer<<||, day>>) for line in lines]
    return Amounts(sum(one.net for one in amounts), sum(one.tax for one in amounts))


def wanted(customer: Customer, city: str) -> bool:
    return customer.country == "@Country@" and (city == "" or customer.city == city)


def report(data: Data, argument: str) -> str:
    rows = [layout.title("Sales in @Country@ by customer")]
    net = tax = buyers = 0
    for customer in data.customers:
        if not wanted(customer, argument):
            continue
        own = Amounts(0, 0)
        count = 0
        for order in data.orders:
            if order.customer == customer.id and selection.sold(order):
                total = sum_of(data, order.lines, customer<<||, order.day>>)
                own = Amounts(own.net + total.net, own.tax + total.tax)
                count += 1
        if count > 0:
            rows.append(layout.row(f"{customer.name} ({count})", layout.money(own.net)))
            buyers += 1
        net += own.net
        tax += own.tax
    rows.append(layout.row("Buyers", str(buyers)))
    rows.append(layout.row("Net", layout.money(net)))
    rows.append(layout.row("Tax", layout.money(tax)))
    rows.append(layout.row("Tax share in percent", str(numbers.share(tax, net))))
    return layout.page(rows)
