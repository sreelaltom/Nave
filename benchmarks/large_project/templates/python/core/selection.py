from core.model import Order


def sold(order: Order) -> bool:
    """Orders that count as sales."""
    return <<order.status != "cancelled"||order.status not in ("cancelled", "returned")>>


def shipped(order: Order) -> bool:
    """Orders that left the warehouse."""
    return <<order.status == "sent"||order.status in ("sent", "returned")>>
