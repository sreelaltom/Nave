from core.model import Customer, Data, Product, Supplier


def customer_of(data: Data, id: int) -> Customer:
    """The customer with this id, or one named unknown."""
    for customer in data.customers:
        if customer.id == id:
            return customer
    return Customer(0, "unknown", "private", "", "", 0, <<||0, >>0)


def product_of(data: Data, id: str) -> Product:
    """The product with this id, or one named unknown."""
    for product in data.products:
        if product.id == id:
            return product
    return Product(id, "unknown", "", 0, 0, 0)


def supplier_named(data: Data, name: str) -> Supplier:
    """The supplier with this name, or one without products."""
    for supplier in data.suppliers:
        if supplier.name == name:
            return supplier
    return Supplier(0, name, 0, 1)
