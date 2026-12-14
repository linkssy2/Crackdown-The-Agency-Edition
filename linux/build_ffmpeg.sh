#!/usr/bin/env bash
# Build the two shared libraries loaded by sdk/runtime/audio/libav.cpp.
set -euo pipefail
if [[ $# != 1 || ! -f "$1" ]]; then
    echo "Usage: bash linux/build_ffmpeg.sh /path/to/ffmpeg-8.1.3.tar.xz" >&2
    exit 2
fi
archive=$(realpath -- "$1")
digest=7138d28c96d9d3e3af4ee3d8cad72741f8ffb40da90c1112235dea3ecd3178a3
printf '%s  %s\n' "$digest" "$archive" | sha256sum -c -
root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)
prefix="$root/.deps/native-linux/ffmpeg"

# Build on a native filesystem. FFmpeg's makefiles require space-free paths.
work=$(mktemp -d /tmp/crackdown-ffmpeg.XXXXXXXX)
trap 'rm -rf -- "$work"' EXIT
tar -xf "$archive" -C "$work"
cd "$work/ffmpeg-8.1.3"
./configure --prefix="$work/install" --cc=clang --cxx=clang++ --arch=x86_64 \
    --extra-cflags=-march=x86-64-v2 --enable-shared --disable-static \
    --disable-autodetect --disable-everything --disable-programs --disable-doc \
    --disable-avdevice --disable-avformat --disable-avfilter --disable-swscale \
    --disable-swresample --disable-network --disable-x86asm \
    --enable-decoder=xma2,wmapro,wmav2
make -j"${JOBS:-4}"
make install
mkdir -p "$prefix"
cp -a "$work/install/." "$prefix/"
cp COPYING.LGPLv2.1 LICENSE.md "$prefix/"
cp ffbuild/config.mak "$prefix/build-config.mak"
