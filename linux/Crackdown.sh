#!/bin/sh
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
if [ -f "$here/linux/launcher.py" ]; then here="$here/linux"; fi
case "${1:-}" in
    prepare|launch) exec "$here/recomplauncher.sh" "$@" ;;
    *) exec python3 -I -B -u "$here/launcher.py" "$@" ;;
esac
