"""The warehouse in @City@. The argument is a category, or empty for all."""
from core import find, layout, numbers, ranking
from core.model import Data, Stock


def here(data: Data, category: str) -> list[Stock]:
    return [
        stock for stock in data.stocks
        if stock.place == "@City@" and category in ("", find.product_of(data, stock.product).category)
    ]


def value_of(data: Data, stock: Stock) -> int:
    """Old goods lose value: above @many@ pieces, each further piece counts @rest@ percent."""
    price = find.product_of(data, stock.product).price
    if stock.count <= @many@:
        return stock.count * price
    return @many@ * price + (stock.count - @many@) * price * @rest@ // 100


def is_low(stock: Stock) -> bool:
    return <<stock.count||stock.count - stock.reserved>> < stock.minimum


def shelves_for(data: Data, stocks: list[Stock]) -> int:
    """Shelves hold @shelf@ grams."""
    weight = sum(stock.count * find.product_of(data, stock.product).weight for stock in stocks)
    return numbers.packs(weight, @shelf@)


def report(data: Data, argument: str) -> str:
    stocks = here(data, argument)
    rows = [layout.title("Warehouse @City@")]
    entries = []
    value = 0
    for stock in stocks:
        own = value_of(data, stock)
        value += own
        entries.append(ranking.Entry(find.product_of(data, stock.product).name, own))
        if is_low(stock):
            name = find.product_of(data, stock.product).name
            rows.append(layout.row(f"Low: {name}", f"{stock.count} of {stock.minimum}"))
    for entry in ranking.top(entries, @top@):
        rows.append(layout.row(f"Valuable: {entry.name}", layout.money(entry.amount)))
    rows.append(layout.row("Value", layout.money(value)))
    rows.append(layout.row("Shelves", str(shelves_for(data, stocks))))
    return layout.page(rows)
