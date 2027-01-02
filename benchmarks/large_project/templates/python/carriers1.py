"""Costs of parcels sent with @Name@, which charges by zone. The argument is a country, or empty for all."""
from core import find, layout, numbers
from core.model import Data, Order


def zone_of(country: str) -> int:
    if country == "Austria":
        return 1
    if country in ("@near@", "Germany"):
        return 2
    return 3


def rate(zone: int) -> int:
    return {1: @small@, 2: @medium@, 3: @large@}[zone]


def parcels_of(data: Data, order: Order) -> int:
    """A parcel holds at most @capacity@ grams, so a heavy order needs several."""
    weight = 0
    for line in order.lines:
        product = find.product_of(data, line.product)
        weight += product.weight * line.count
    if weight == 0:
        return 1
    return numbers.packs(weight, @capacity@)


def report(data: Data, argument: str) -> str:
    rows = [layout.title("Parcels with @Name@ by zone")]
    total = 0
    for zone in [1, 2, 3]:
        parcels = 0
        for order in data.orders:
            country = find.customer_of(data, order.customer).country
            if order.carrier == "@name@" and <<order.status == "sent"||order.status in ("sent", "returned")>> and zone_of(country) == zone:
                if argument in ("", country):
                    parcels += parcels_of(data, order)
        cost = parcels * rate(zone)
        rows.append(layout.row(f"Zone {zone}, {parcels} parcels", layout.money(cost)))
        total += cost
    rows.append(layout.row("Fuel", layout.money(total * @percent@ // 100)))
    rows.append(layout.row("Cost", layout.money(total + total * @percent@ // 100)))
    return layout.page(rows)
