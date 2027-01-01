from dataclasses import dataclass


@dataclass
class Product:
    sku: str
    name: str
    price: int
    category: str
    stock: int


# Every product on sale. Prices are in cents.
def products() -> list[Product]:
    return [
        Product("A1", "Green Tea", 450, "drink", 20),
        Product("B2", "Coffee Beans", 1299, "drink", 5),
        Product("C3", "Mug", 899, "kitchen", 0),
        Product("D4", "Tea Pot", 3499, "kitchen", 2),
        Product("E5", "Honey", 650, "food", 12),
    ]


# Returns the position of a SKU, or -1 if it is unknown.
def find(products: list[Product], sku: str) -> int:
    for index, product in enumerate(products):
        if product.sku == sku:
            return index
    return -1


# Names of the products in a category, joined by commas.
def in_category(products: list[Product], category: str) -> str:
    return ", ".join(p.name for p in products if p.category == category)
