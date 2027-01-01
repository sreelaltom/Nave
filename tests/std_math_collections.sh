#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
cp std/*.nave "$tmp/"
cat > "$tmp/main.nave" <<'PROGRAM'
import "math.nave" as math
import "collections.nave" as items
unit Main
    out Bool
    let values = [4, -2, 7]
    if math.ClampInt(20, 0, 10) == 10
        if math.AbsInt(-4) == 4
            if math.MinDecimal(1.5, 2.5) == 1.5
                if items.SumInt(values) == 9
                    if items.ContainsInt(values, -2)
                        => items.LastInt(values).value == 7
                    else
                        => false
                    end
                else
                    => false
                end
            else
                => false
            end
        else
            => false
        end
    else
        => false
    end
end
PROGRAM
for backend in native c; do
    [ "$(./build/nave run "$tmp/main.nave" --backend "$backend")" = true ]
done
# check TYPE EXPRESSION EXPECTED
check() {
    printf 'import "math.nave" as math\nimport "collections.nave" as items\nunit Main\n    out %s\n    => %s\nend\n' "$1" "$2" > "$tmp/main.nave"
    for backend in native c; do
        actual=$(./build/nave run "$tmp/main.nave" --backend "$backend")
        [ "$actual" = "$3" ] || { echo "$backend: $2 gave $actual, expected $3" >&2; exit 1; }
    done
}
check 'List[Int]' '[math.SignInt(-4), math.SignInt(0), math.ModInt(-7, 3), math.ModInt(7, -3), math.GcdInt(-12, 18), math.LcmInt(4, 6), math.LcmInt(0, 0), math.PowInt(-3, 5), math.PowInt(2, 64), math.PowInt(2, -1)]' '[-1, 0, 2, -2, 6, 12, 0, -243, 0, 0]'
check 'List[Bool]' '[math.IsEven(-2), math.IsOdd(-3), math.IsOdd(4)]' '[true, true, false]'
check 'List[Decimal]' '[math.Floor(-1.5), math.Ceil(-1.5), math.Round(-1.5), math.Round(2.5), math.Round(0.49999999999999994), math.Truncate(-1.5), math.Floor(1e300), math.Ceil(1.0 / 0)]' '[-2, -1, -2, 3, 0, -1, 1.0000000000000001e+300, inf]'
check 'List[Decimal]' '[math.Sqrt(9), math.Sqrt(0.25), math.Sqrt(0), math.Sqrt(1.0 / 0), math.PowDecimal(2, -2), math.PowDecimal(1.5, 2), math.AbsDecimal(-2.5), math.ClampDecimal(5, 0, 1.5)]' '[3, 0.5, 0, inf, 0.25, 2.25, 2.5, 1.5]'
check Bool 'math.Sqrt(-1) != math.Sqrt(-1)' true
check 'List[List[Int]]' '[items.RangeInt(-1, 3), items.RangeInt(3, 3), items.SortInt([3, -1, 2, 3, 0]), items.SortInt(List[Int]()), items.ReverseInt([1, 2, 3]), items.ConcatInt([1], [2, 3]), items.SliceInt([1, 2, 3, 4], 1, 2), items.DistinctInt([2, 1, 2, 1])]' '[[-1, 0, 1, 2], [], [-1, 0, 2, 3, 3], [], [3, 2, 1], [1, 2, 3], [2, 3], [2, 1]]'
check 'List[Int]' '[items.IndexOfInt([5, 6], 6), items.IndexOfInt([5], 1), items.CountInt([1, 2, 1], 1), items.MinimumInt([3, 1, 2]).value, items.MaximumInt([3, 1, 2]).value]' '[1, -1, 2, 1, 3]'
check 'List[Bool]' '[items.MinimumInt(List[Int]()).present, items.MaximumInt(List[Int]()).present, items.FirstText(List[Text]()).present, items.ContainsText(["a"], "a"), items.ContainsText(["a"], "b")]' '[false, false, false, true, false]'
check 'List[List[Text]]' '[items.ReverseText(["a", "b"]), items.ConcatText(["a"], ["b"]), items.SliceText(["a", "b", "c"], 1, 9), items.DistinctText(["a", "a", "b"])]' '[[b, a], [a, b], [b, c], [a, b]]'
check 'List[Text]' '[items.FirstText(["a", "b"]).value, items.LastText(["a", "b"]).value, toText(items.IndexOfText(["a", "b"], "b")), toText(items.CountText(["a", "a"], "a"))]' '[a, b, 1, 2]'
# A large range must not exhaust the stack.
check Int 'items.SumInt(items.RangeInt(0, 1000000))' 499999500000
echo "std.math and std.collections tests passed"
