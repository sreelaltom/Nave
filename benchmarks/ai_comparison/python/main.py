import sys

import catalog
import orders
import report


def main(customer: str, lines: str, coupon: str) -> str:
    products = catalog.products()
    order = orders.Order(1, customer, orders.parse_lines(lines), coupon)
    if not orders.can_fill(products, order):
        return "Not in stock"
    placed = [order]
    return "\n".join([
        report.receipt(products, order),
        report.summary(products, placed),
        "Top: " + report.top_customer(products, placed),
        "Drinks: " + catalog.in_category(products, "drink"),
    ])


if __name__ == "__main__":
    print(main(*sys.argv[1:]))
