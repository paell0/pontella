#!/bin/bash
# Run once per mode in a fresh container, as an unprivileged user without networking.
set -euo pipefail
echo "Testing offline profile mode $MODE"
export XDG_DATA_HOME="$HOME/user data"
fallback="$XDG_DATA_HOME/pontella-appimage/Data"
mkdir "portable folder"
cd "portable folder"
cp /packages/*.AppImage ./Pontella
chmod +x ./Pontella
case "$MODE" in
    portable) profile=Data ;;
    existing) mkdir -m700 Data; chmod 555 .; profile=Data ;;
    readonly) chmod 555 .; profile="$fallback" ;;
    *) exit 2 ;;
esac
timeout 20 ./Pontella --appimage-extract-and-run --lang en --check | grep "^encryption: openssl, OpenSSL 3"
test ! -e "$fallback"
./Pontella --appimage-extract-and-run --lang en &
pid=$!
timeout 25 xdotool search --sync --onlyvisible --name "^Pontella$"
kill -0 "$pid"
test -s "$profile/identity.pem"
test "$(stat -c %a "$profile")" = 700
if [[ $MODE == readonly ]]; then
    test ! -e Data
else
    test ! -e "$fallback"
fi
echo "Offline main window opened ($MODE)"
