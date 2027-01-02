"""Write the large program of the trial in Nave or Python.

python3 benchmarks/large_project/generate.py nave|python DIRECTORY [--changed]
Both languages come from paired templates and the same values. --changed writes the
reference solution for CHANGES.md, whose answers the grader expects.
"""
from pathlib import Path
import re
import sys

here = Path(__file__).resolve().parent
CATEGORIES = ["tools", "garden", "kitchen", "office", "toys"]
COUNTRIES = ["Austria", "Germany", "Italy", "France", "Spain", "Poland", "Denmark", "Norway", "Greece", "Ireland", "Hungary", "Croatia", "Finland", "Portugal", "Belgium"]
CARRIERS = ["nordpost", "alpina", "rapid", "blueline", "cargofix", "donau", "meteor", "pelikan", "quickbox", "tandem"]
SUPPLIERS = ["Adler", "Brunner", "Castor", "Dorn", "Eiger", "Falk", "Gruber", "Hofer", "Iris", "Jasper"]
CITIES = ["Vienna", "Graz", "Linz", "Salzburg", "Wels", "Steyr", "Villach", "Bregenz"]
MONTHS = [("January", 31), ("February", 28), ("March", 31), ("April", 30), ("May", 31), ("June", 30),
          ("July", 31), ("August", 31), ("September", 30), ("October", 31), ("November", 30), ("December", 31)]
SEGMENTS = ["loyal", "growing", "dormant", "starter", "premium", "casual", "seasonal", "wholesale"]
CAMPAIGNS = ["spring", "summer", "harvest", "winter", "jubilee", "schoolstart", "blackweek", "opening", "clearance", "newsletter"]
GROUPS = ["private", "trade", "public"]

# name, purpose, title, the statement in Nave and in Python. << || >> separates the program from its solution.
AUDITS = [
    ("unpaid", "Orders that are not paid in full.", "unpaid orders",
     "    => selection.Sold(order) and order.paid < pricing.<<Gross(order)||OrderTotal(order, customer)>>",
     "    return selection.sold(order) and order.paid < pricing.<<gross(order)||order_total(order, customer)>>"),
    ("overpaid", "Orders that were paid more than once or too much.", "overpaid orders",
     "    => order.paid > pricing.OrderTotal(order, customer)", "    return order.paid > pricing.order_total(order, customer)"),
    ("empty", "Orders without any pieces.", "empty orders",
     "    var pieces = 0\n    for line in order.lines\n        set pieces = pieces + line.count\n    end\n    => pieces == 0",
     "    return sum(line.count for line in order.lines) == 0"),
    ("heavy", "Orders above 30 kg, which need two people.", "heavy orders",
     '    => order.status == "open" and WeightOf(data, order) > 30000', '    return order.status == "open" and weight_of(data, order) > 30000'),
    ("large", "Orders above 2000 euros, which need a second signature.", "large orders",
     "    => selection.Sold(order) and pricing.OrderTotal(order, customer) > 200000",
     "    return selection.sold(order) and pricing.order_total(order, customer) > 200000"),
    ("credit", "Orders whose open amount is above the credit of the customer.", "credit limits",
     "    => selection.Sold(order) and pricing.OrderTotal(order, customer) - order.paid > customer.credit",
     "    return selection.sold(order) and pricing.order_total(order, customer) - order.paid > customer.credit"),
    ("foreign", "Orders above 500 euros to other countries, which need customs papers.", "customs papers",
     '    => order.status == "open" and customer.country != "Austria" and pricing.OrderTotal(order, customer) > 50000',
     '    return order.status == "open" and customer.country != "Austria" and pricing.order_total(order, customer) > 50000'),
    ("late", "Open orders from before July 2026.", "late orders",
     '    => order.status == "open" and order.day < dates.Day("2026-07-01")',
     '    return order.status == "open" and order.day < dates.day("2026-07-01")'),
    ("unknown", "Orders with a customer or product that does not exist.", "unknown names",
     '    for line in order.lines\n        if find.ProductOf(data, line.product).name == "unknown"\n            => true\n        end\n    end\n    => customer.name == "unknown"',
     '    products = [find.product_of(data, line.product).name for line in order.lines]\n    return "unknown" in [customer.name, *products]'),
    ("free", "Orders that are open but cost nothing.", "orders for free",
     '    => order.status == "open" and pricing.OrderTotal(order, customer) == 0',
     '    return order.status == "open" and pricing.order_total(order, customer) == 0'),
]
# name, record, list, header, cells in Nave and in Python
EXPORTS = [
    ("orders", "Order", "id;day;customer;status;total",
     '    let customer = find.CustomerOf(data, item.customer)\n    let total = toText(pricing.OrderTotal(item, customer))\n    => joinText([toText(item.id), dates.Show(item.day), Cell(customer.name), item.status, total], ";")',
     '    customer = find.customer_of(data, item.customer)\n    total = str(pricing.order_total(item, customer))\n    return ";".join([str(item.id), dates.show(item.day), cell(customer.name), item.status, total])'),
    ("customers", "Customer", "id;name;group;country;city;discount",
     '    => joinText([toText(item.id), Cell(item.name), item.group, item.country, Cell(item.city), toText(item.discount)], ";")',
     '    return ";".join([str(item.id), cell(item.name), item.group, item.country, cell(item.city), str(item.discount)])'),
    ("products", "Product", "id;name;category;price;weight",
     '    => joinText([item.id, Cell(item.name), item.category, toText(item.price), toText(item.weight)], ";")',
     '    return ";".join([item.id, cell(item.name), item.category, str(item.price), str(item.weight)])'),
    ("stocks", "Stock", "product;name;place;count;minimum",
     '    let name = find.ProductOf(data, item.product).name\n    => joinText([item.product, Cell(name), item.place, toText(item.count), toText(item.minimum)], ";")',
     '    name = find.product_of(data, item.product).name\n    return ";".join([item.product, cell(name), item.place, str(item.count), str(item.minimum)])'),
    ("suppliers", "Supplier", "id;name;days;pack",
     '    => joinText([toText(item.id), Cell(item.name), toText(item.days), toText(item.pack)], ";")',
     '    return ";".join([str(item.id), cell(item.name), str(item.days), str(item.pack)])'),
]


def modules():
    """Group, name, template and values of every command."""
    for i, country in enumerate(COUNTRIES):
        yield "sales", country.lower(), f"sales{i % 3}", dict(
            Country=country, free=1000 + 500 * (i % 4), limit=40000 + 5000 * i, tax=17 + i % 9, reduced=5 + i % 6,
            category=CATEGORIES[i % 5], fee=150 + 30 * i, many=3 + i % 5)
    for i, name in enumerate(CARRIERS):
        yield "carriers", name, f"carriers{i % 2}", dict(
            name=name, Name=name.capitalize(), box=200 + 50 * i, small=390 + 20 * i, medium=690 + 25 * i, large=1090 + 40 * i,
            step=35 + 5 * i, near=COUNTRIES[1 + i % 6], nearfee=250 + 20 * i, farfee=700 + 35 * i, bulk=2 + i % 3,
            percent=4 + i, capacity=12000 + 1500 * i, extra="", farfee_heavy=700 + 35 * i + 450)
    for i in range(11):
        category = CATEGORIES[i % 5]
        name = f"{category}-{GROUPS[i // 2 % 3]}" if i % 2 == 0 else f"{category}-commission"
        yield "categories", name, f"categories{i % 2}", dict(
            category=category, group=GROUPS[i // 2 % 3], few=4 + i, shown=3 + i % 4, many=4 + i % 7, high=6 + i % 5, low=2 + i % 3)
    for i, name in enumerate(SUPPLIERS):
        yield "suppliers", name.lower(), "suppliers0", dict(Name=name, least=1 + i % 3, factor=2 + i % 2, cost=48 + 3 * i, speed=7 + i)
    for i, (month, days) in enumerate(MONTHS):
        yield "months", month.lower(), f"months{i % 2}", dict(
            Month=month, first=f"2026-{i + 1:02}-01", last=f"2026-{i + 1:02}-{days}", big=60000 + 5000 * i, weight=2 + i % 2,
            target=300000 + 25000 * i, tax=18 + i % 5, alarm=50 + 5 * (i % 6))
    for i, name in enumerate(SEGMENTS):
        yield "segments", name, "segments0", dict(
            Name=name, often=3 + i % 4, money=9000 + 1500 * i, recent=40 + 20 * i, bonus=5 + 2 * (i % 3), least=5 * (i % 4),
            most=60 + 40 * (i % 3), without=GROUPS[i % 3])
    for i, city in enumerate(CITIES):
        yield "places", city.lower(), "places0", dict(City=city, many=20 + 10 * i, rest=90 - 7 * i, shelf=150000 + 25000 * i, top=2 + i % 3)
    for i, name in enumerate(CAMPAIGNS):
        start = 1 + i % 10
        yield "campaigns", name, f"campaigns{i % 2}", dict(
            Name=name, category=CATEGORIES[(i + 2) % 5], first=f"2026-{start:02}-05", last=f"2026-{start + 2:02}-20", least=500 + 250 * i,
            without=GROUPS[i % 3], cost=15000 + 2500 * i, margin=28 + 2 * i, extra=3 + i % 4, cut=5 + i % 11)
    for name, purpose, title, nave, python in AUDITS:
        yield "audits", name, "audits0", dict(Purpose=purpose, title=title, navecheck=nave, pythoncheck=python)
    for name, record, header, nave, python in EXPORTS:
        yield "exports", name, "exports0", dict(title=name, Record=record, list=name, header=header, naverow=nave, pythonrow=python)


TOP = {
    "nave": ('''import "../core/find.nave" as find
import "../core/layout.nave" as layout
import "../core/model.nave" as model
import "../core/numbers.nave" as numbers
import "../core/pricing.nave" as pricing
import "../core/ranking.nave" as ranking
import "../core/selection.nave" as selection

# The customers with the largest sales. The argument is their number, or empty for 5.
export unit Report
    data: model.Data
    argument: Text
    out Text
    var entries = List[ranking.Entry]()
    for customer in data.customers
        var spent = 0
        var orders = 0
        for order in data.orders
            if order.customer == customer.id and selection.Sold(order)
                set spent = spent + pricing.OrderTotal(order, customer)
                set orders = orders + 1
            end
        end
        if orders > 0
            set entries = append(entries, ranking.Entry(customer.name, spent))
        end
    end
    var rows = [layout.Title("Top customers")]
    var total = 0
    for entry in ranking.Top(entries, numbers.IntOr(argument, 5))
        set rows = append(rows, layout.Row(entry.name, layout.Money(entry.amount)))
        set total = total + entry.amount
    end
    set rows = append(rows, layout.Row("Together", layout.Money(total)))
    => layout.Page(rows)
end
'''), "python": ('''"""The customers with the largest sales. The argument is their number, or empty for 5."""
from core import layout, numbers, pricing, ranking, selection
from core.model import Data


def report(data: Data, argument: str) -> str:
    entries = []
    for customer in data.customers:
        orders = [order for order in data.orders if order.customer == customer.id and selection.sold(order)]
        if orders:
            entries.append(ranking.Entry(customer.name, sum(pricing.order_total(order, customer) for order in orders)))
    best = ranking.top(entries, numbers.int_or(argument, 5))
    rows = [layout.title("Top customers")]
    rows += [layout.row(entry.name, layout.money(entry.amount)) for entry in best]
    rows.append(layout.row("Together", layout.money(sum(entry.amount for entry in best))))
    return layout.page(rows)
''')}


def generate(language, target, changed=False):
    suffix = {"nave": ".nave", "python": ".py"}[language]
    source = here / "templates" / language

    def fill(text, values):
        text = re.sub(r"@(\w+)@", lambda found: str(values[found[1]]), text)
        return re.sub(r"<<(.*?)\|\|(.*?)>>", lambda found: found[2 if changed else 1], text, flags=re.S)

    def write(path, text):
        path = Path(target) / path
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_text(text)

    for path in sorted((source / "core").iterdir()):
        if path.suffix == suffix:
            write("core/" + path.name, fill(path.read_text(), {}))
    groups = {}
    for group, name, template, values in modules():
        if changed and name == "nordpost":
            heavy = values["farfee_heavy"]
            values["extra"] = f"    if weight > 20000\n        => {heavy}\n    end\n" if language == "nave" else f"    if weight > 20000:\n        return {heavy}\n"
        groups.setdefault(group, []).append(name)
        write(f"{group}/{name.replace('-', '_')}{suffix}", fill((source / (template + suffix)).read_text(), values))
    if changed:
        groups["top"] = ["customers"]
        write("top/customers" + suffix, TOP[language])
    for group, names in groups.items():
        plain = [name.replace("-", "_") for name in names]
        if language == "nave":
            imports = "\n".join(f'import "{name}.nave" as {name}' for name in sorted(plain))
            branches = "\n".join(f'    {"else " if i else ""}if command == "{group}-{name}"\n        => {plain[i]}.Report(data, argument)' for i, name in enumerate(names))
        else:
            imports = "\n".join(f"from {group} import {name}" for name in sorted(plain))
            branches = "\n".join(f'    "{group}-{name}": {plain[i]}.report,' for i, name in enumerate(names))
        write(f"{group}/index{suffix}", fill((source / ("index" + suffix)).read_text(), dict(imports=imports, branches=branches, group=group)))
    if language == "nave":
        imports = "\n".join(f'import "{group}/index.nave" as {group}' for group in sorted(groups))
        branches = "\n".join(f'    {"else " if i else ""}if text.StartsWith(command, "{group}-")\n        => {group}.Run(data, command, argument)' for i, group in enumerate(groups))
    else:
        imports = "\n".join(f"from {group} import index as {group}" for group in sorted(groups))
        branches = "\n".join(f'    "{group}": {group},' for group in groups)
    write("main" + suffix, fill((source / ("main" + suffix)).read_text(), dict(imports=imports, branches=branches)))


if __name__ == "__main__":
    generate(sys.argv[1], sys.argv[2], "--changed" in sys.argv)
