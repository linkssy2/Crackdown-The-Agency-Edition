#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
export RECOMPLAUNCHER=1
if [ "$#" -eq 0 ]; then
    exec python3 -I -B -u "$root/linux/launcher.py"
fi
case "$1" in
    prepare|launch) exec python3 -I -B -u "$root/payload/setup_backend.py" --root="$root" --recomplauncher "$@" ;;
    *) echo "Expected prepare or launch." >&2; exit 2 ;;
esac
