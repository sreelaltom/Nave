#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
# Keep the limit small and independent of the host configuration.
ulimit -s 1024
cat > "$tmp/int.nave" <<'PROGRAM'
unit Depth
    n: Int
    out Int
    if n == 0
        => 0
    else
        => Depth(n - 1) + 1
    end
end
unit Main
    n: Int
    out Int
    => Depth(n)
end
PROGRAM
# Text uses the dynamic glibc executable and overflows with runtime calls active.
cat > "$tmp/text.nave" <<'PROGRAM'
unit Repeat
    n: Int
    out Text
    if n == 0
        => ""
    else
        let prefix = "a" + "b"
        => prefix + Repeat(n - 1)
    end
end
unit Main
    n: Int
    out Int
    => size(Repeat(n))
end
PROGRAM
printf 'nave: stack overflow\n' > "$tmp/expected"
for program in int text; do
    ./build/nave build "$tmp/$program.nave" --backend native -o "$tmp/$program"
    status=0
    "$tmp/$program" 10000000 > "$tmp/out" 2> "$tmp/err" || status=$?
    [ "$status" = 1 ]
    [ ! -s "$tmp/out" ]
    cmp "$tmp/expected" "$tmp/err"
done
# Recursion within the limit still completes.
[ "$("$tmp/int" 5000)" = 5000 ]
[ "$("$tmp/text" 1000)" = 2000 ]
echo "Stack overflow tests passed"
