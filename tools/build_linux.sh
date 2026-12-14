#!/usr/bin/env bash
# Private XEXRecomp outputs and pinned dependencies are prepared locally.
set -euo pipefail
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
cd "$root"
out=out/build/linux-native
build=out/build/linux-host
mkdir -p "$out" "$build"
jobs=${JOBS:-6}
log_run() {
    local tag=$1 status=0
    shift
    "$@" >"$build/$tag.log" 2>&1 || status=$?
    echo "$status" >"$build/$tag.exit"
    tail -n 12 "$build/$tag.log"
    return "$status"
}
bash tools/build_linux_guest.sh
log_run configure cmake -S linux -B "$build" -G Ninja \
    -DCMAKE_C_COMPILER="${CC:-clang-22}" -DCMAKE_CXX_COMPILER="${CXX:-clang++-22}" \
    -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_FLAGS_RELEASE="-O2 -DNDEBUG" \
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -Dnative="$root/.deps/native-linux" \
    -Dsdl_archive="${CRACKDOWN_SDL3_ARCHIVE:-}" "$@"
log_run build cmake --build "$build" --target Crackdown xex_recomp --parallel "$jobs"
log_run module "$out/Crackdown" --check
log_run launcher bash linux/Crackdown.sh --check
log_run tests python3 -B linux/test_launcher.py
