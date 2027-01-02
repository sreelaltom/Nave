#!/bin/sh
set -eu
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
for type in Int Decimal Bool Text; do
    printf 'unit Main\n    x: %s\n    out %s\n    => x\nend\n' "$type" "$type" > "$tmp/$type.nave"
    for backend in native c; do
        ./build/nave build "$tmp/$type.nave" --backend "$backend" -o "$tmp/$type-$backend"
    done
done
run() {
    program=$1; shift
    status=0
    "$tmp/$program" "$@" > "$tmp/out" 2> "$tmp/err" || status=$?
}
# same TYPE ARGS...: both backends must agree on output, diagnostic and status.
same() {
    type=$1; shift
    run "$type-native" "$@"
    native=$status
    mv "$tmp/out" "$tmp/native-out"; mv "$tmp/err" "$tmp/native-err"
    run "$type-c" "$@"
    if [ "$native" != "$status" ] || ! cmp "$tmp/native-out" "$tmp/out" ||
       ! cmp "$tmp/native-err" "$tmp/err"; then
        echo "backends differ for $type: $*" >&2
        exit 1
    fi
}
rejects() {
    message=$1; shift
    same "$@"
    [ "$status" = 2 ] && [ ! -s "$tmp/out" ] && [ "$(cat "$tmp/err")" = "$message" ]
}
accepts() {
    expected=$1; shift
    same "$@"
    [ "$status" = 0 ] && [ ! -s "$tmp/err" ] && [ "$(cat "$tmp/out")" = "$expected" ]
}
accepts 5 Int " 5"
accepts 5 Int "+5"
accepts -5 Int "$(printf ' \t\n\v\f\r-5')"
accepts 7 Int 007
accepts 9223372036854775807 Int 9223372036854775807
accepts -9223372036854775808 Int -9223372036854775808
for value in "" " " - + "- 5" "5 " --5 +-5 5x x5 0x5 1.5 9223372036854775808 \
             -9223372036854775809 99999999999999999999999; do
    rejects "invalid number" Int "$value"
done
accepts 1.5 Decimal " 1.5"
for value in "" " " x "1.5 " 1e999; do
    rejects "invalid number" Decimal "$value"
done
accepts true Bool true
accepts false Bool false
for value in "" " true" True 1 truee tru falsee fals; do
    rejects "expected Bool" Bool "$value"
done
accepts " a " Text " a "
for type in Int Decimal Bool Text; do
    rejects "wrong number of arguments" "$type"
    rejects "wrong number of arguments" "$type" 1 2
done
# A program whose output is lost must not look successful.
if [ -c /dev/full ]; then
    for type in Int Decimal Bool Text 'List[Int]'; do
        case $type in Int) value=42;; Decimal) value=1.5;; Bool) value=true;; Text) value='"a"';; *) value='[1, 2]';; esac
        printf 'unit Main\n    out %s\n    => %s\nend\n' "$type" "$value" > "$tmp/output.nave"
        for backend in native c; do
            ./build/nave build "$tmp/output.nave" --backend $backend -o "$tmp/output"
            "$tmp/output" > /dev/null || { echo "$type fails on $backend" >&2; exit 1; }
            status=0
            "$tmp/output" > /dev/full 2> "$tmp/message" || status=$?
            [ "$status:$(cat "$tmp/message")" = "1:nave: cannot write the output" ] || { echo "$type hides a full disk on $backend" >&2; exit 1; }
        done
    done
fi
echo "Argument tests passed"
