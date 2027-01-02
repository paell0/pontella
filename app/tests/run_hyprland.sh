#!/bin/bash
# A private bus, compositor, clipboard and home. Never fall back to the host socket.
set -euo pipefail
if [[ $1 != --session ]]; then
    root=$(mktemp -d /tmp/pt.XXXXXXXX)
    trap 'rm -rf -- "$root"' EXIT
    mkdir -m700 "$root/home" "$root/run"
    env -i HOME="$root/home" XDG_RUNTIME_DIR="$root/run" PATH="$PATH" \
        LD_LIBRARY_PATH="${LD_LIBRARY_PATH:-}" LANG=C.UTF-8 \
        dbus-run-session -- bash "$0" --session "$(realpath "$1")"
    exit
fi
build=$2
cd "$XDG_RUNTIME_DIR"
cleanup() {
    rc=$?
    if (( rc )); then tail -n 40 parent.log child.log || true; fi
    if [[ -n ${child:-} ]]; then kill "$child" 2>/dev/null || true; fi
    kill "$parent" 2>/dev/null || true
    wait || true
}
kwin_wayland --virtual --no-lockscreen --socket test-parent >parent.log 2>&1 &
parent=$!
trap cleanup EXIT
for i in {1..100}; do
    [[ -S test-parent ]] && break
    kill -0 "$parent"
    sleep .1
done
[[ -S test-parent ]]
echo 'hl.monitor({output="",mode="preferred",position="auto",scale=1})' > test.lua
WAYLAND_DISPLAY=test-parent HYPRLAND_NO_SD_NOTIFY=1 HYPRLAND_NO_SD_VARS=1 \
    Hyprland --config "$PWD/test.lua" >child.log 2>&1 &
child=$!
for i in {1..200}; do
    kill -0 "$child"
    for lock in hypr/*/hyprland.lock; do
        [[ -f $lock ]] || continue
        export HYPRLAND_INSTANCE_SIGNATURE=$(basename "$(dirname "$lock")")
        export WAYLAND_DISPLAY=$(sed -n '2p' "$lock")
        if [[ $WAYLAND_DISPLAY == wayland-* && -S $WAYLAND_DISPLAY ]] && hyprctl -j monitors | grep -q '"name"'; then
            export QT_QPA_PLATFORM=wayland XDG_CURRENT_DESKTOP=Hyprland PONTELLA_TEST_ISOLATED_HYPRLAND=1
            timeout 60 "$build/test-hyprland" | tee session.log
            timeout 60 "$build/tests" hyprlandLoopback | tee loop.log
            grep -q 'PASS .*HyprlandTest::controls()' session.log
            grep -q 'PASS .*Tests::hyprlandLoopback()' loop.log
            ! grep -q '^SKIP' session.log loop.log || exit 1
            exit 0
        fi
    done
    sleep .1
done
exit 1
