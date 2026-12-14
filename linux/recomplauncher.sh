#!/bin/sh
set -eu
root=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
exec python3 -I -B "$root/payload/setup_backend.py" --root="$root" --recomplauncher "$@"
