#!/bin/sh
set -eu
nave=./build/nave
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
for backend in native c; do
    [ "$("$nave" run examples/std/text.nave --backend "$backend")" = 'Hello, Nave' ]
done
cp std/text.nave std/core.nave "$tmp/"
cat > "$tmp/main.nave" <<'PROGRAM'
import "text.nave" as text
unit Main
    out Bool
    let empty = text.Join(List[Text](), ",")
    let single = text.Join(["é"], ",")
    let blanks = text.Join(["", "x", ""], "|")
    let lines = text.JoinLines(["a", "b"])
    if text.IsEmpty(empty)
        if single == "é"
            if blanks == "|x|"
                if lines == "a\nb"
                    => text.Surround("x", "[", "]") == "[x]"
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
    [ "$("$nave" run "$tmp/main.nave" --backend "$backend")" = true ]
done
# check TYPE EXPRESSION EXPECTED
check() {
    printf 'import "text.nave" as text\nunit Main\n    out %s\n    => %s\nend\n' "$1" "$2" > "$tmp/main.nave"
    for backend in native c; do
        actual=$("$nave" run "$tmp/main.nave" --backend "$backend")
        [ "$actual" = "$3" ] || { echo "$backend: $2 gave $actual, expected $3" >&2; exit 1; }
    done
}
check 'List[List[Text]]' '[text.Split("a, b", ", "), text.Lines("x\ny"), text.Characters("né")]' '[[a, b], [x, y], [n, é]]'
check 'List[Int]' '[text.IndexOf("héllo", "l"), text.IndexOf("a", "z"), text.IndexOf("a", ""), text.Count("banana", "an"), text.Count("a", "")]' '[2, -1, 0, 2, 0]'
check 'List[Bool]' '[text.Contains("nave", "av"), text.StartsWith("nave", "na"), text.StartsWith("nave", "av"), text.EndsWith("nave", "ve"), text.EndsWith("ve", "nave"), text.EndsWith("nave", "")]' '[true, true, false, true, false, true]'
check 'List[Text]' '[text.Slice("héllo", 1, 3), text.Slice("abc", -1, 2), text.Slice("abc", 2, 9), text.Replace("a-b-c", "-", "+"), text.Replace("a", "", "x")]' '[éll, a, c, a+b+c, a]'
check 'List[Text]' '[text.Trim(" \t a b\r\n"), text.TrimStart("  a ") + "|", "|" + text.TrimEnd(" a  "), text.Trim("  ")]' '[a b, a |, | a, ]'
check 'List[Text]' '[text.Repeat("ab", 3), text.Repeat("a", -1), text.PadLeft("7", 3, "0"), text.PadRight("ab", 5, "xy"), text.PadLeft("long", 2, " "), text.PadLeft("a", 3, "")]' '[ababab, , 007, abxyx, long, a]'
check 'List[Text]' '[text.Format("{} + {} = {}", [toText(1), toText(2), toText(3)]), text.Format("{} {}", ["a"]), text.Format("{}", ["a", "b"]), text.FormatDecimal(2.5, 2)]' '[1 + 2 = 3, a {}, a, 2.50]'
for backend in native c; do
    [ "$("$nave" run examples/std/report.nave --backend "$backend")" = "$(printf '  2 ..1.41\n 10 ..3.16\n144 .12.00')" ]
done
echo "std.text tests passed"
