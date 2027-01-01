import catalog
import money
import orders


# One receipt row, such as 2 x Mug: 17.98
def line_row(products: list[catalog.Product], line: orders.Line) -> str:
    index = catalog.find(products, line.sku)
    if index < 0:
        return f"Unknown item {line.sku}"
    price = money.show(orders.line_total(products, line))
    return f"{line.quantity} x {products[index].name}: {price}"


# The full receipt, one row per line of text.
def receipt(products: list[catalog.Product], order: orders.Order) -> str:
    rows = [f"Order {order.id} for {order.customer}"]
    rows += [line_row(products, line) for line in order.lines]
    subtotal = orders.subtotal(products, order)
    discount = orders.coupon_discount(order.coupon, subtotal)
    rows.append(f"Shipping: {money.show(orders.shipping(subtotal - discount))}")
    rows.append(f"Total: {money.show(orders.total(products, order))}")
    return "\n".join(rows)


# Number of orders and total revenue.
def summary(products: list[catalog.Product], placed: list[orders.Order]) -> str:
    revenue = sum(orders.total(products, order) for order in placed)
    return f"Orders: {len(placed)}\nRevenue: {money.show(revenue)}"


# Customer who pays the most. Empty text if there are no orders.
def top_customer(products: list[catalog.Product], placed: list[orders.Order]) -> str:
    best = max(placed, key=lambda order: orders.total(products, order), default=None)
    return best.customer if best else ""
