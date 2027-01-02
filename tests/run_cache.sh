#!/bin/sh
# nave run keeps built programs and must never run an outdated one.
set -eu
nave=$PWD/build/nave
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
[ "$(uname -s)-$(uname -m)" = Linux-x86_64 ] || { echo "Run cache tests skipped"; exit 0; }
export NAVE_CACHE="$tmp/cache"
mkdir "$tmp/app" "$tmp/app/lib"
ln -s "$PWD/std" "$tmp/app/std"
cd "$tmp/app"
printf 'export unit Value\n    out Int\n    => 1\nend\n' > lib/one.nave
printf 'export unit Value\n    out Int\n    => 2\nend\n' > lib/two.nave
ln -s lib/one.nave link.nave
cat > main.nave <<'PROGRAM'
import "link.nave" as link
import "std/io.nave" as io

unit Main
    name: Text
    out Text
    => name + toText(link.Value())
end

unit Other
    uses console
    out Int
    do io.WriteLine("x")
    => 5
end
PROGRAM
stored() { ls "$NAVE_CACHE" | wc -l; }
expect() {
    wanted=$1; shift
    actual=$("$nave" run "$@" 2>&1) || true
    [ "$actual" = "$wanted" ] || { echo "expected $wanted, got $actual" >&2; exit 1; }
}
built() { stat -c %i "$NAVE_CACHE"/*.run | sort; }

# The second run uses the stored program, with its own arguments and exit status.
expect a1 main.nave a
[ "$(stored)" = 1 ]
before=$(built)
expect "b c'1" main.nave "b c'"
expect "wrong number of arguments" main.nave
status=0; "$nave" run main.nave 2> /dev/null || status=$?; [ "$status" = 2 ]
[ "$(built)" = "$before" ]
[ "$(stat -c %a "$NAVE_CACHE")" = 700 ]

# Changes to an imported file, even with an old date, and to where a link leads.
printf 'export unit Value\n    out Int\n    => 3\nend\n' > lib/one.nave
touch -d 2001-01-01 lib/one.nave
expect a3 main.nave a
ln -sf lib/two.nave link.nave
expect a2 main.nave a
rm link.nave
if "$nave" run main.nave a > /dev/null 2>&1; then echo "ran without its import" >&2; exit 1; fi
ln -s lib/two.nave link.nave
expect a2 main.nave a
echo 'unit Broken' >> main.nave
if "$nave" run main.nave a > /dev/null 2>&1; then echo "ran a broken program" >&2; exit 1; fi
sed -i '$d' main.nave
expect a2 main.nave a

# Entries and capabilities have programs of their own.
expect "$(printf 'x\n5')" main.nave --entry Other
if "$nave" run main.nave --entry Other --allow files > /dev/null 2>&1; then echo "ignored --allow" >&2; exit 1; fi
expect "$(printf 'x\n5')" main.nave --entry Other
# A stored program names places as seen from the directory it was started in.
printf 'unit Main\n    at: Int\n    out Int\n    let items = [1]\n    => items[at]\nend\n' > stop.nave
"$nave" run stop.nave 4 2> "$tmp/here" || true
(cd lib; "$nave" run ../stop.nave 4 2> "$tmp/there" || true)
(cd lib; NAVE_CACHE= "$nave" run ../stop.nave 4 2> "$tmp/fresh" || true)
cmp "$tmp/there" "$tmp/fresh"

# A damaged file, or a directory that others may write to, is not used.
for file in "$NAVE_CACHE"/*.run; do printf '#!/bin/sh\necho wrong\n' > "$file"; done
expect a2 main.nave a
expect a2 main.nave a
for file in "$NAVE_CACHE"/*.run; do printf '#!/bin/sh\necho wrong\n' > "$file"; done
before=$(built)
chmod 777 "$NAVE_CACHE"
expect a2 main.nave a
[ "$(built)" = "$before" ]
chmod 700 "$NAVE_CACHE"
# Running works without a place to store programs.
(export NAVE_CACHE=; expect a2 main.nave a)
(export NAVE_CACHE=/proc/none; expect a2 main.nave a)
(unset NAVE_CACHE XDG_CACHE_HOME HOME; expect a2 main.nave a)
(unset NAVE_CACHE; export XDG_CACHE_HOME="$tmp/shared"; expect a2 main.nave a; ls "$tmp/shared/nave" | grep -q run)

# Many runs at the same time each give a whole answer.
rm -rf "$NAVE_CACHE"
for i in 1 2 3 4 5 6 7 8; do "$nave" run main.nave a > "$tmp/out$i" & done
wait
for i in 1 2 3 4 5 6 7 8; do [ "$(cat "$tmp/out$i")" = a2 ]; done
[ "$(stored)" = 1 ]
# Only the newest 50 are kept.
for i in $(seq 60); do cp main.nave "$NAVE_CACHE/old$i.run"; touch -d 2001-01-01 "$NAVE_CACHE/old$i.run"; done
expect "$(printf 'x\n5')" main.nave --entry Other
[ "$(stored)" = 50 ]
expect a2 main.nave a
echo "Run cache tests passed"
