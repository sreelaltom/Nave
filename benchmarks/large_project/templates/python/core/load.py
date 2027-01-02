import json

from core import dates
from core.model import Customer, Data, Line, Order, Product, Stock, Supplier


def customer(item: dict) -> Customer:
<<||    until = dates.day(item["discount_until"]) if "discount_until" in item else 0
>>    return Customer(item["id"], item["name"], item["group"], item["country"], item["city"], item["discount"], <<||until, >>item["credit"])


def product(item: dict) -> Product:
    return Product(item["id"], item["name"], item["category"], item["price"], item["weight"], item["supplier"])


def stock(item: dict) -> Stock:
    return Stock(item["product"], item["place"], item["count"], <<||item.get("reserved", 0), >>item["minimum"])


def line(item: dict) -> Line:
    return Line(item["product"], item["count"], item["price"])


def order(item: dict) -> Order:
    lines = [line(one) for one in item["lines"]]
    return Order(item["id"], item["customer"], dates.day(item["day"]), item["status"], item["carrier"], item["paid"], lines)


def supplier(item: dict) -> Supplier:
    return Supplier(item["id"], item["name"], item["days"], item["pack"])


def load(path: str) -> Data:
    """Reads the data file."""
    with open(path, encoding="utf-8") as file:
        document = json.load(file)
    return Data(
        [customer(item) for item in document["customers"]],
        [product(item) for item in document["products"]],
        [stock(item) for item in document["stocks"]],
        [order(item) for item in document["orders"]],
        [supplier(item) for item in document["suppliers"]],
    )
