from dataclasses import dataclass

import catalog
import money


@dataclass
class Line:
    sku: str
    quantity: int


@dataclass
class Order:
    id: int
    customer: str
    lines: list[Line]
    coupon: str


# Reads a whole number. Returns -1 unless the text is only digits.
def parse_count(source: str) -> int:
    return int(source) if source.isascii() and source.isdigit() else -1


# Reads lines such as A1:2,B2:1. Entries without one colon are skipped.
def parse_lines(source: str) -> list[Line]:
    lines = []
    for entry in source.split(","):
        parts = entry.split(":")
        if len(parts) == 2:
            lines.append(Line(parts[0], parse_count(parts[1])))
    return lines


# Bulk discount in basis points.
def bulk_rate(quantity: int) -> int:
    if quantity >= 100:
        return 1500
    if quantity >= 10:
        return 500
    return 0


# Price of a line after bulk discount. An unknown SKU costs 0.
def line_total(products: list[catalog.Product], line: Line) -> int:
    index = catalog.find(products, line.sku)
    if index < 0:
        return 0
    full = products[index].price * line.quantity
    return full - money.share(full, bulk_rate(line.quantity))


# Sum of all line totals, before coupon and shipping.
def subtotal(products: list[catalog.Product], order: Order) -> int:
    return sum(line_total(products, line) for line in order.lines)


# Cents taken off by a coupon. Unknown coupons give 0.
def coupon_discount(coupon: str, subtotal: int) -> int:
    if coupon == "SAVE10":
        return money.share(subtotal, 1000)
    if coupon == "FLAT5":
        return 500
    return 0


# Shipping is free from 50.00 up.
def shipping(amount: int) -> int:
    return 0 if amount >= 5000 else 599


# What the customer pays: subtotal, less coupon, plus shipping.
def total(products: list[catalog.Product], order: Order) -> int:
    before = subtotal(products, order)
    discounted = before - coupon_discount(order.coupon, before)
    return discounted + shipping(discounted)


# Whether stock covers the order.
def can_fill(products: list[catalog.Product], order: Order) -> bool:
    for line in order.lines:
        index = catalog.find(products, line.sku)
        if index < 0 or products[index].stock < line.quantity:
            return False
    return True
