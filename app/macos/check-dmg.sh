#!/bin/bash
set -euo pipefail
base="$HOME/Library/Caches/pontella-build"
test ! -e "$base.away"
mv "$base" "$base.away"
trap 'mv "$base.away" "$base"' EXIT
cd "$RUNNER_TEMP/out"
shasum -a 256 -c ./*.dmg.sha256
hdiutil attach -quiet -nobrowse -readonly -mountpoint "$RUNNER_TEMP/dmg" ./*.dmg
ls -la "$RUNNER_TEMP/dmg"
cp -R "$RUNNER_TEMP/dmg/Pontella.app" "$RUNNER_TEMP/Pontella.app"
hdiutil detach -quiet "$RUNNER_TEMP/dmg"
codesign --verify --deep --strict --verbose=2 "$RUNNER_TEMP/Pontella.app"
env -i HOME="$HOME" PATH=/usr/bin:/bin "$RUNNER_TEMP/Pontella.app/Contents/MacOS/Pontella" --lang en --check
