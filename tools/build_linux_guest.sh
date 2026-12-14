#!/usr/bin/env bash
set -eu
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
out=${CRACKDOWN_LINUX_OUT:-"$root/out/build/linux-native"}
mkdir -p "$out/guest"
run() {
    local tag="$1" result=0
    shift
    "$@" > "$out/guest/$tag.log" 2>&1 || result=$?
    printf '%s\n' "$result" > "$out/guest/$tag.exit"
    tail -n 15 "$out/guest/$tag.log"
    return "$result"
}
run configure cmake -S "$root/linux/guest" -B "$out/guest" -G Ninja \
    -DCMAKE_CXX_COMPILER="${CXX:-clang++-22}" -DCMAKE_BUILD_TYPE=Release \
    -DCRACKDOWN_GUEST_OUTPUT="$out" "$@"
run build cmake --build "$out/guest" --parallel "${JOBS:-6}"
run verify cmake --build "$out/guest" --target verify_guests --parallel "${JOBS:-6}"
