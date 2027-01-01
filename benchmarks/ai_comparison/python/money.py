# Formats cents as dollars. 1234 gives 12.34 and -5 gives -0.05.
def show(cents: int) -> str:
    amount = abs(cents)
    plain = f"{amount // 100}.{amount % 100:02}"
    return "-" + plain if cents < 0 else plain


# Takes a share of an amount. 100 basis points are 1%. Halves round up.
def share(cents: int, basis_points: int) -> int:
    return (cents * basis_points + 5000) // 10000
