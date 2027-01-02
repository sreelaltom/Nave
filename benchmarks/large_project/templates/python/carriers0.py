"""Costs of parcels sent with @Name@. The argument is the first day to include, or empty."""
from core import dates, find, layout, numbers, selection
from core.model import Data, Order


def weight_of(data: Data, order: Order) -> int:
    return sum(line.count * find.product_of(data, line.product).weight for line in order.lines) + @box@


def base_cost(weight: int) -> int:
    """The price by weight, within Austria."""
    if weight <= 2000:
        return @small@
    if weight <= 10000:
        return @medium@
    return @large@ + numbers.packs(weight - 10000, 1000) * @step@


def surcharge(country: str, weight: int) -> int:
    """Surcharges for other countries."""
    if country == "Austria":
        return 0
    if country == "@near@":
        return @nearfee@
@extra@    return @farfee@


def cost_of(data: Data, order: Order) -> int:
    weight = weight_of(data, order)
    country = find.customer_of(data, order.customer).country
    return base_cost(weight) + surcharge(country, weight)


def report(data: Data, argument: str) -> str:
    first = dates.day(argument)
    rows = [layout.title("Parcels with @Name@")]
    parcels = weight = cost = 0
    for order in data.orders:
        if order.carrier == "@name@" and selection.shipped(order) and order.day >= first:
            own = cost_of(data, order)
            parcels += 1
            weight += weight_of(data, order)
            cost += own
            rows.append(layout.row(f"{dates.show(order.day)} order {order.id}", layout.money(own)))
    rows.append(layout.row("Parcels", str(parcels)))
    rows.append(layout.row("Weight in kg", str(numbers.packs(weight, 1000))))
    rows.append(layout.row("Cost", layout.money(cost)))
    if parcels > @bulk@:
        rows.append(layout.row("Bulk discount", layout.money(-(cost * @percent@ // 100))))
    return layout.page(rows)
