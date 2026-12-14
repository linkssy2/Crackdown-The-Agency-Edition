#!/bin/sh
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
if [ -f "$here/linux/launcher.py" ]; then here="$here/linux"; fi
exec python3 -B "$here/launcher.py" "$@"
