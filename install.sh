#!/usr/bin/env bash
set -euo pipefail
CDPATH= cd -P -- "$(dirname -- "${BASH_SOURCE[0]}")"

archive=Crackdown-The-Agency-Edition-0.1.10-Linux-x86_64.AppImage
url="https://github.com/linkssy2/Crackdown-The-Agency-Edition/releases/download/v0.1.10/$archive"
sha=9fb9ff925b9ac06d5491afe617c4ce05fc88e5d2a1f95e83b930f802ee4f401c
target='Crackdown Linux'

if [[ -e $target || -L $target ]]; then
    echo "Keeping the existing '$target'. Run this installer in a fresh folder." >&2
    exit 1
fi
command -v python3 >/dev/null || { echo 'Install Python 3.10 or newer first.' >&2; exit 1; }

work=$(mktemp -d ./.agency-install.XXXXXXXX)
trap 'rm -rf -- "$work"' EXIT
trap 'exit 1' HUP INT TERM
if [[ -e $archive || -L $archive ]]; then
    [[ -f $archive ]] || { echo "Expected a regular file named $archive." >&2; exit 1; }
    cp -- "$archive" "$work/$archive"
else
    curl -q --fail --location --proto '=https' --proto-redir '=https' --output "$work/$archive" "$url" ||
        curl -q --fail --location --proto '=https' --proto-redir '=https' --output "$work/$archive" "https://gitlab.com/linkssy4/crackdown-the-agency-edition/-/raw/release-assets/v0.1.10/$archive?inline=false"
fi
printf '%s  %s\n' "$sha" "$work/$archive" | sha256sum --check -
mkdir "$work/game"
chmod +x "$work/$archive"
mv -- "$work/$archive" "$work/game/$archive"
if [[ ! -x $work/game/$archive ]]; then
    echo 'Check that the installation folder allows executables.' >&2
    exit 1
fi

# RENAME_NOREPLACE also protects a destination created during download.
python3 -I - "$work/game" "$target" <<'PY'
import ctypes, os, sys

libc = ctypes.CDLL(None, use_errno=True)
if libc.renameat2(-100, os.fsencode(sys.argv[1]), -100, os.fsencode(sys.argv[2]), 1):
    sys.exit(f"Could not install to '{sys.argv[2]}'. {os.strerror(ctypes.get_errno())}. "
             "Use a fresh folder on a native Linux filesystem such as ext4.")
PY

echo "Installed in $PWD/$target"
echo "Put your disc and Title Update 6 in '${XDG_DATA_HOME:-$HOME/.local/share}/Crackdown/assets/'."
echo "Run './$target/$archive' and choose Install → Prepare from assets."
