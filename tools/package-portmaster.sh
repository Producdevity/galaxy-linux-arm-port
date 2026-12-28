#!/bin/bash
# Usage: [PROGRAM_LIST=FILE] tools/package-portmaster.sh BUILD_DIR OUTPUT_DIR
set -euo pipefail

if [ $# -ne 2 ]; then
    echo "usage: [PROGRAM_LIST=FILE] $0 BUILD_DIR OUTPUT_DIR" >&2
    exit 2
fi
root=$(cd "$(dirname "$0")/.." && pwd)
if [ -n "${PROGRAM_LIST:-}" ]; then
    if ! head -1 "$PROGRAM_LIST" | grep -qx '# galaxy program list 1'; then
        echo "PROGRAM_LIST is not a program list: $PROGRAM_LIST" >&2
        exit 1
    fi
    shipped=$(grep -vc '^#' "$root/packaging/ports/smg/smg/programs.list")
    given=$(grep -vc '^#' "$PROGRAM_LIST")
    if [ "$given" -lt "$shipped" ] && [ -z "${ALLOW_SHORTER_PROGRAM_LIST:-}" ]; then
        echo "PROGRAM_LIST has $given entries, the tracked list $shipped; set ALLOW_SHORTER_PROGRAM_LIST=1 to package it" >&2
        exit 1
    fi
fi
build=$(cd "$1" && pwd)
mkdir -p "$2"
out=$(cd "$2" && pwd)
strip=$(sed -n 's/^CMAKE_STRIP:FILEPATH=//p' "$build/CMakeCache.txt")
port="$out/smg"

for binary in galaxy galaxy-setup; do
    [ -f "$build/$binary" ] || {
        echo "missing $build/$binary; build the galaxy and galaxy-setup targets" >&2
        exit 1
    }
done

rm -rf "$port" "$out/smg.zip"
cp -R "$root/packaging/ports/smg" "$port"
"$strip" -o "$port/smg/galaxy.aarch64" "$build/galaxy"
"$strip" -o "$port/smg/galaxy-setup" "$build/galaxy-setup"
cp "$root/tools/assets/RMGE01-rev0-gamedata.sha1" "$port/smg/galaxy-gamedata.sha1"
[ -z "${PROGRAM_LIST:-}" ] || cp "$PROGRAM_LIST" "$port/smg/programs.list"
mkdir "$port/smg/licenses"
cp "$root/LICENSE" "$port/smg/licenses/LICENSE.galaxy.txt"
cp "$root/third_party/petari/LICENSE" "$port/smg/licenses/LICENSE.petari.txt"
cp "$root/src/platform/button_glyphs/LICENSE.kenney.txt" "$port/smg/licenses/LICENSE.kenney.txt"
starlet=$(sed -n 's/^GALAXY_STARLET_DIR:PATH=//p' "$build/CMakeCache.txt")
[ -f "$starlet/LICENSE" ] || {
    echo "no Starlet LICENSE in $starlet" >&2
    exit 1
}
cp "$starlet/LICENSE" "$port/smg/licenses/LICENSE.starlet.txt"
cp "$starlet/third_party/zstd/LICENSE" "$port/smg/licenses/LICENSE.zstd.txt"
overlay=$(sed -n 's/^sbc_port_overlay_SOURCE_DIR:STATIC=//p' "$build/CMakeCache.txt")
[ -f "$overlay/LICENSE" ] || {
    echo "no sbc-port-overlay LICENSE in $overlay" >&2
    exit 1
}
cp "$overlay/LICENSE" "$port/smg/licenses/LICENSE.sbc-port-overlay.txt"
[ -f "$overlay/vendor/spleen/LICENSE" ] || {
    echo "no Spleen LICENSE in $overlay/vendor/spleen" >&2
    exit 1
}
cp "$overlay/vendor/spleen/LICENSE" "$port/smg/licenses/LICENSE.spleen.txt"

stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
cp "$port/Super Mario Galaxy.sh" "$stage/"
cp -R "$port/smg" "$stage/smg"
cp "$port/port.json" "$port/gameinfo.xml" "$port/screenshot.jpg" "$port/cover.png" "$stage/smg/"
cp "$port/README.md" "$stage/smg/smg.md"
(cd "$stage" && COPYFILE_DISABLE=1 zip -qrX9 "$out/smg.zip" "Super Mario Galaxy.sh" smg)
echo "$port"
echo "$out/smg.zip"
