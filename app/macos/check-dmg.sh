#!/bin/bash
set -euo pipefail
base="$HOME/Library/Caches/pontella-build"
test ! -e "$base.away"
mv "$base" "$base.away"
trap 'mv "$base.away" "$base"' EXIT
cd "$RUNNER_TEMP/out"
shasum -a 256 -c ./*.dmg.sha256 ./*.zip.sha256
ditto -x -k ./*-portable.zip "$RUNNER_TEMP/portable"
cd "$RUNNER_TEMP/portable"
test ! -e Pontella/Data
for folder in Pontella "Moved Pontella"; do
    bundle="$folder/Pontella.app"
    codesign --verify --deep --strict "$bundle"
    PONTELLA_LOOPBACK=1 "$bundle/Contents/MacOS/Pontella" --hidden --port 0 &
    pid=$!
    for i in {1..50}; do
        [[ -s "$folder/Data/identidad.pem" ]] && kill -0 "$pid" && break
        sleep 0.2
    done
    sleep 1
    kill "$pid"
    wait "$pid" || true
    test -s "$folder/Data/identidad.pem"
    if [[ $folder == Pontella ]]; then
        before=$(shasum -a 256 < "$folder/Data/identidad.pem")
        mv Pontella "Moved Pontella"
    else
        [[ $before == "$(shasum -a 256 < "$folder/Data/identidad.pem")" ]]
    fi
done
cd "$RUNNER_TEMP/out"
hdiutil attach -quiet -nobrowse -readonly -mountpoint "$RUNNER_TEMP/dmg" ./*.dmg
ls -la "$RUNNER_TEMP/dmg"
cp -R "$RUNNER_TEMP/dmg/Pontella.app" "$RUNNER_TEMP/Pontella.app"
hdiutil detach -quiet "$RUNNER_TEMP/dmg"
codesign --verify --deep --strict --verbose=2 "$RUNNER_TEMP/Pontella.app"
env -i HOME="$HOME" PATH=/usr/bin:/bin "$RUNNER_TEMP/Pontella.app/Contents/MacOS/Pontella" --lang en --check
