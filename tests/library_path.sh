#!/bin/sh
# Programs outside the repository find the standard library, also from an installed compiler.
set -eu
nave=$PWD/build/nave
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
make -s install DESTDIR="$tmp" PREFIX=/opt
mkdir -p "$tmp/app/deep" "$tmp/cache"
chmod 700 "$tmp/cache"
cd "$tmp/app"
cat > deep/main.nave <<'P'
import "std/text.nave" as text

unit Main
    out Text
    => text.Trim(" found ")
end
P
same() { [ "$2" = "$3" ] || { printf '%s: got %s, expected %s\n' "$1" "$2" "$3" >&2; exit 1; }; }
for compiler in "$nave" "$tmp/opt/bin/nave"; do
    for backend in native c; do same "$compiler $backend" "$("$compiler" run deep/main.nave --backend $backend)" found; done
    same names "$("$compiler" context deep/main.nave text.Trim | head -1)" '# edit std/text.nave:137'
done
# A std folder beside the program comes first, also when the program was already stored.
NAVE_CACHE=$tmp/cache
export NAVE_CACHE
same stored "$("$nave" run deep/main.nave)" found
same again "$("$nave" run deep/main.nave)" found
mkdir deep/std
printf 'export unit Trim\n    text: Text\n    out Text\n    => "own"\nend\n' > deep/std/text.nave
same own "$("$nave" run deep/main.nave)" own
rm -r deep/std
same removed "$("$nave" run deep/main.nave)" found
printf 'import "std/nothing.nave" as n\nunit Main\n    out Int\n    => 1\nend\n' > bad.nave
same missing "$("$nave" check bad.nave 2>&1 | head -1)" 'bad.nave:1: cannot read module std/nothing.nave'
case $("$nave" check deep 2>&1) in *'deep is a directory, give the file that has the Main unit') ;; *) echo 'directory message' >&2; exit 1;; esac
case $("$nave" --version) in 'nave '[0-9]*) ;; *) echo 'version' >&2; exit 1;; esac
make -s -C "${nave%/build/nave}" uninstall DESTDIR="$tmp" PREFIX=/opt
[ ! -e "$tmp/opt/bin/nave" ] && [ ! -e "$tmp/opt/lib/nave" ]
echo "Library path checks passed"
