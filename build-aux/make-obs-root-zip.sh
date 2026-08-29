#!/bin/zsh
# Repackage the per-user Windows zip (obs-ptz-tracking/bin/64bit + /data) into
# the "drop into the OBS folder" layout (obs-plugins/64bit + data/obs-plugins/).
# Usage: make-obs-root-zip.sh <portable-zip> <version> <out-dir>
set -e
SRC_ZIP="$1"; VER="$2"; OUT="${3:-.}"
WORK="$(mktemp -d)"
NAME="obs-ptz-tracking"
/usr/bin/unzip -q "$SRC_ZIP" -d "$WORK/src"
ROOT="$WORK/root"
mkdir -p "$ROOT/obs-plugins/64bit" "$ROOT/data/obs-plugins/$NAME"
cp "$WORK/src/$NAME/bin/64bit/$NAME.dll" "$ROOT/obs-plugins/64bit/"
# (skip the .pdb: debug symbols aren't needed for install)
cp -R "$WORK/src/$NAME/data/." "$ROOT/data/obs-plugins/$NAME/"
OUTZIP="$OUT/${NAME}-${VER}-windows-x64-obs-root.zip"
( cd "$ROOT" && /usr/bin/zip -q -r -X "$OUTZIP" obs-plugins data )
echo "$OUTZIP"
/usr/bin/unzip -l "$OUTZIP"
