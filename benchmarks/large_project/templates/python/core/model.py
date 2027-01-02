"""The records of the whole program. Amounts are cents, weights grams and days counted from 1970."""
from dataclasses import dataclass


@dataclass(frozen=True)
class Customer:
    id: int
    name: str
    group: str  # private, trade or public
    country: str
    city: str
    discount: int  # percent
<<||    discount_until: int  # the last day of the discount, or 0 when it does not end
>>    credit: int


@dataclass(frozen=True)
class Product:
    id: str
    name: str
    category: str
    price: int
    weight: int
    supplier: int


@dataclass(frozen=True)
class Stock:
    product: str
    place: str
    count: int
<<||    reserved: int
>>    minimum: int


@dataclass(frozen=True)
class Line:
    """price is the price of one piece when the order was made."""
    product: str
    count: int
    price: int


@dataclass(frozen=True)
class Order:
    id: int
    customer: int
    day: int
    status: str  # open, sent or cancelled
    carrier: str
    paid: int
    lines: list[Line]


@dataclass(frozen=True)
class Supplier:
    id: int
    name: str
    days: int
    pack: int


@dataclass(frozen=True)
class Data:
    customers: list[Customer]
    products: list[Product]
    stocks: list[Stock]
    orders: list[Order]
    suppliers: list[Supplier]
