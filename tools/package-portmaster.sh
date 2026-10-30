#!/bin/bash
# Builds the PortMaster port folder (the layout a ports/smg pull request uses)
# and an installable smg.zip from an aarch64 build directory.
# Usage: tools/package-portmaster.sh BUILD_DIR OUTPUT_DIR
set -euo pipefail

if [ $# -ne 2 ]; then
    echo "usage: $0 BUILD_DIR OUTPUT_DIR" >&2
    exit 2
fi
root=$(cd "$(dirname "$0")/.." && pwd)
build=$(cd "$1" && pwd)
mkdir -p "$2"
out=$(cd "$2" && pwd)
strip=$(sed -n 's/^CMAKE_STRIP:FILEPATH=//p' "$build/CMakeCache.txt")
port="$out/smg"

for binary in galaxy galaxy-setup; do
    [ -f "$build/$binary" ] || { echo "missing $build/$binary; build the galaxy and galaxy-setup targets" >&2; exit 1; }
done

rm -rf "$port" "$out/smg.zip"
cp -R "$root/packaging/ports/smg" "$port"
"$strip" -o "$port/smg/galaxy.aarch64" "$build/galaxy"
"$strip" -o "$port/smg/galaxy-setup" "$build/galaxy-setup"
cp "$root/tools/assets/RMGE01-rev0-gamedata.sha1" "$port/smg/galaxy-gamedata.sha1"
mkdir "$port/smg/licenses"
cp "$root/LICENSE" "$port/smg/licenses/LICENSE.galaxy.txt"
cp "$root/third_party/petari/LICENSE" "$port/smg/licenses/LICENSE.petari.txt"
cp "$root/third_party/zstd/LICENSE" "$port/smg/licenses/LICENSE.zstd.txt"

# PortMaster's release zips keep the launcher at the root and move the catalogue
# files into the port folder, with the README renamed after the port.
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
cp "$port/Super Mario Galaxy.sh" "$stage/"
cp -R "$port/smg" "$stage/smg"
cp "$port/port.json" "$port/gameinfo.xml" "$port/screenshot.jpg" "$stage/smg/"
cp "$port/README.md" "$stage/smg/smg.md"
(cd "$stage" && COPYFILE_DISABLE=1 zip -qrX9 "$out/smg.zip" "Super Mario Galaxy.sh" smg)
echo "$port"
echo "$out/smg.zip"
