#!/bin/sh
set -eu
nave=./build/nave
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
for backend in native c; do
    [ "$("$nave" run examples/std/text.nave --backend "$backend")" = 'Hello, Nave' ]
done
cp std/text.nave "$tmp/text.nave"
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
