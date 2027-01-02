"""What to order from @Name@. The argument is a place, or empty for all."""
from core import find, layout, numbers
from core.model import Data, Product, Stock


def needed_for(stock: Stock, pack: int) -> int:
    """Pieces to order, in full packs. @Name@ sends at least @least@ packs."""
<<    if stock.count >= stock.minimum:
        return 0
    packs = numbers.packs(stock.minimum * @factor@ - stock.count, pack)||    free = stock.count - stock.reserved
    if free >= stock.minimum:
        return 0
    packs = numbers.packs(stock.minimum * @factor@ - free, pack)>>
    return max(packs, @least@) * pack


def cost_of(product: Product, count: int) -> int:
    """We pay @cost@ percent of the list price."""
    return product.price * count * @cost@ // 100


def is_urgent(stock: Stock, days: int) -> bool:
    return <<stock.count||(stock.count - stock.reserved)>> * @speed@ < stock.minimum * days


def report(data: Data, argument: str) -> str:
    supplier = find.supplier_named(data, "@Name@")
    rows = [layout.title("Order for @Name@")]
    cost = urgent = checked = 0
    for stock in data.stocks:
        product = find.product_of(data, stock.product)
        if product.supplier == supplier.id and argument in ("", stock.place):
            needed = needed_for(stock, supplier.pack)
            checked += 1
            if needed > 0:
                rows.append(layout.row(f"{product.name} for {stock.place}", str(needed)))
                cost += cost_of(product, needed)
                if is_urgent(stock, supplier.days):
                    urgent += 1
    rows.append(layout.row("Checked", str(checked)))
    rows.append(layout.row("Urgent", str(urgent)))
    rows.append(layout.row("Cost", layout.money(cost)))
    return layout.page(rows)
