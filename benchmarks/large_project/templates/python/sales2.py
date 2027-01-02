"""Sales to customers in @Country@ by product category. The argument is the first day to include, or empty."""
from dataclasses import dataclass

from core import dates, find, layout, numbers, pricing
from core.model import Customer, Data, Line


@dataclass(frozen=True)
class Sale:
    line: Line
    buyer: Customer
<<||    day: int
>>

def sales_since(data: Data, first: int) -> list[Sale]:
    """All lines sold to this country since a day."""
    sales = []
    for order in data.orders:
        buyer = find.customer_of(data, order.customer)
        if <<order.status != "cancelled"||order.status not in ("cancelled", "returned")>> and buyer.country == "@Country@" and order.day >= first:
            sales.extend(Sale(line, buyer<<||, order.day>>) for line in order.lines)
    return sales


def amount_in(data: Data, sales: list[Sale], category: str) -> int:
    amount = 0
    for sale in sales:
        if find.product_of(data, sale.line.product).category == category:
            amount += pricing.line_total(sale.line, sale.buyer<<||, sale.day>>)
    return amount


def fees_for(sales: list[Sale]) -> int:
    """Deliveries here cost @fee@ cents for each line with more than @many@ pieces."""
    return sum(@fee@ for sale in sales if sale.line.count > @many@)


def report(data: Data, argument: str) -> str:
    sales = sales_since(data, dates.day(argument))
    rows = [layout.title("Sales in @Country@ by category")]
    total = 0
    for category in ["tools", "garden", "kitchen", "office", "toys"]:
        amount = amount_in(data, sales, category)
        if amount > 0:
            rows.append(layout.row(category, layout.money(amount)))
        total += amount
    fees = fees_for(sales)
    rows.append(layout.row("Lines", str(len(sales))))
    rows.append(layout.row("Total", layout.money(total)))
    rows.append(layout.row("Fees", layout.money(fees)))
    rows.append(layout.row("Fees in percent", str(numbers.share(fees, total))))
    rows.append(layout.row("Tax", layout.money(pricing.tax_of(total + fees, @tax@))))
    return layout.page(rows)
