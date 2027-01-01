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
