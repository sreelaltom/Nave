"""The best @group@ customers and products for @category@. The argument is the number of products to list."""
from core import find, layout, numbers, pricing, ranking, selection
from core.model import Data, Product


def earned_with(data: Data, product: Product) -> int:
    """What customers of this group paid for a product."""
    earned = 0
    for order in data.orders:
        customer = find.customer_of(data, order.customer)
        if selection.sold(order) and customer.group == "@group@":
            for line in order.lines:
                if line.product == product.id:
                    earned += pricing.line_total(line, customer<<||, order.day>>)
    return earned


def pieces_sold(data: Data, product: Product) -> int:
    pieces = 0
    for order in data.orders:
        if selection.sold(order) and find.customer_of(data, order.customer).group == "@group@":
            pieces += sum(line.count for line in order.lines if line.product == product.id)
    return pieces


def mark(pieces: int) -> str:
    """Products that sold fewer than @few@ pieces are slow."""
    if pieces == 0:
        return " (unsold)"
    return " (slow)" if pieces < @few@ else ""


def report(data: Data, argument: str) -> str:
    count = numbers.int_or(argument, @shown@)
    entries = []
    total = 0
    for product in data.products:
        if product.category == "@category@":
            earned = earned_with(data, product)
            label = product.name + mark(pieces_sold(data, product))
            entries.append(ranking.Entry(label, earned))
            total += earned
    rows = [layout.title("Products for @category@, @group@ customers")]
    for entry in ranking.top(entries, count):
        rows.append(layout.row(entry.name, layout.money(entry.amount)))
    rows.append(layout.row("Products", str(len(entries))))
    rows.append(layout.row("All products", layout.money(total)))
    return layout.page(rows)
