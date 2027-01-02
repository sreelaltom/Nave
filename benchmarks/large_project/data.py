"""Data files for the large program. python3 benchmarks/large_project/data.py DIRECTORY writes all of them."""
import json
from pathlib import Path
import random
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from generate import CARRIERS, CATEGORIES, CITIES, COUNTRIES, GROUPS, SUPPLIERS

NAMES = ["Huber", "Maier", "Rossi", "Dubois", "Garcia", "Kowalski", "Jensen", "Hansen", "Papadakis", "Murphy", "Nagy", "Horvat", "Virtanen", "Silva", "Peeters"]
GOODS = ["Hammer", "Rake", "Pan", "Stapler", "Robot", "Saw", "Spade", "Kettle", "Folder", "Puzzle", "Drill", "Hose", "Knife", "Lamp", "Kite"]


def make(seed, discounts=False, reserved=False, returned=False):
    pick = random.Random(seed)
    customers = []
    for i in range(45):
        customer = dict(id=i + 1, name=f"{NAMES[i % 15]} {'ABC'[i // 15]}", group=pick.choice(GROUPS), country=COUNTRIES[i % 15],
                        city=pick.choice(CITIES), discount=pick.choice([0, 3, 5, 8, 12, 20]), credit=pick.randrange(10000, 150000))
        if discounts and i % 4:
            customer["discount"] = pick.choice([5, 8, 12, 20])
            customer["discount_until"] = f"2026-{pick.randrange(1, 13):02}-{pick.randrange(1, 29):02}"
        customers.append(customer)
    products = [dict(id=f"P{i + 1:02}", name=GOODS[i % 15] + (" XL" if i >= 15 else ""), category=CATEGORIES[i % 5],
                     price=pick.randrange(250, 9000), weight=pick.randrange(50, 4000), supplier=i % 10 + 1) for i in range(30)]
    stocks = []
    for product in products:
        for city in pick.sample(CITIES, 4):
            stock = dict(product=product["id"], place=city, count=pick.randrange(0, 90), minimum=pick.randrange(5, 50))
            if reserved and pick.random() < 0.7:
                stock["reserved"] = pick.randrange(0, stock["count"] + 1)
            stocks.append(stock)
    orders = []
    for i in range(260):
        lines = []
        for product in pick.sample(products, pick.randrange(1, 5)):
            lines.append(dict(product=product["id"], count=pick.choice([1, 1, 2, 3, 5, 8, 12]), price=product["price"] - pick.randrange(0, 50)))
        buyer = customers[pick.randrange(45)]
        status = pick.choice(["open", "sent", "sent", "sent", "cancelled"] + ["returned"] * (2 if returned else 0))
        gross = sum(line["count"] * line["price"] for line in lines)
        net = sum(line["count"] * line["price"] - line["count"] * line["price"] * buyer["discount"] // 100 for line in lines)
        orders.append(dict(id=1000 + i, customer=buyer["id"], day=f"2026-{pick.randrange(1, 13):02}-{pick.randrange(1, 29):02}", status=status,
                           carrier=pick.choice(CARRIERS), paid=pick.choice([0, net, net, net, net // 2, gross, gross + 500]), lines=lines))
    orders[7]["customer"] = 99
    orders[9]["lines"] = []
    suppliers = [dict(id=i + 1, name=name, days=2 + i % 9, pack=pick.choice([1, 4, 6, 10, 12])) for i, name in enumerate(SUPPLIERS)]
    return dict(customers=customers, products=products, stocks=stocks, orders=orders, suppliers=suppliers)


FILES = {"example": dict(seed=1), "plain": dict(seed=2), "discounts": dict(seed=3, discounts=True),
         "reserved": dict(seed=4, reserved=True), "returned": dict(seed=5, returned=True)}

if __name__ == "__main__":
    for name, options in FILES.items():
        (Path(sys.argv[1]) / f"{name}.json").write_text(json.dumps(make(**options), indent=1) + "\n")
