from core.model import Customer, Line, Order


def line_total(line: Line, customer: Customer<<||, day: int>>) -> int:
    """What a customer pays for a line, after the discount of the customer."""
    gross = line.count * line.price
<<||    if customer.discount_until != 0 and day > customer.discount_until:
        return gross
>>    return gross - gross * customer.discount // 100


def order_total(order: Order, customer: Customer) -> int:
    """What a customer pays for an order."""
    return sum(line_total(line, customer<<||, order.day>>) for line in order.lines)


def gross(order: Order) -> int:
    """An order at list prices, without any discount."""
    return sum(line.count * line.price for line in order.lines)


def tax_of(amount: int, percent: int) -> int:
    """Tax on an amount, rounded to the nearest cent."""
    return (amount * percent + 50) // 100
