#!/bin/bash
# Builds the PortMaster port folder (the layout a ports/galaxy pull request uses)
# and an installable galaxy.zip from an aarch64 build directory.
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
port="$out/galaxy"

for binary in galaxy galaxy-setup; do
    [ -f "$build/$binary" ] || { echo "missing $build/$binary; build the galaxy and galaxy-setup targets" >&2; exit 1; }
done

rm -rf "$port" "$out/galaxy.zip"
cp -R "$root/packaging/ports/galaxy" "$port"
"$strip" -o "$port/galaxy/galaxy.aarch64" "$build/galaxy"
"$strip" -o "$port/galaxy/galaxy-setup" "$build/galaxy-setup"
cp "$root/tools/assets/RMGE01-rev0-gamedata.sha1" "$port/galaxy/galaxy-gamedata.sha1"
mkdir "$port/galaxy/licenses"
cp "$root/LICENSE" "$port/galaxy/licenses/LICENSE.galaxy.txt"
cp "$root/third_party/petari/LICENSE" "$port/galaxy/licenses/LICENSE.petari.txt"
cp "$root/third_party/zstd/LICENSE" "$port/galaxy/licenses/LICENSE.zstd.txt"

# PortMaster's release zips keep the launcher at the root and move the catalogue
# files into the port folder, with the README renamed after the port.
stage=$(mktemp -d)
trap 'rm -rf "$stage"' EXIT
cp "$port/Super Mario Galaxy.sh" "$stage/"
cp -R "$port/galaxy" "$stage/galaxy"
cp "$port/port.json" "$port/gameinfo.xml" "$port/screenshot.png" "$stage/galaxy/"
cp "$port/README.md" "$stage/galaxy/galaxy.md"
(cd "$stage" && COPYFILE_DISABLE=1 zip -qrX9 "$out/galaxy.zip" "Super Mario Galaxy.sh" galaxy)
echo "$port"
echo "$out/galaxy.zip"
