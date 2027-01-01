#!/bin/bash
# Runs all tests, each in its own process and several in parallel. Usage: run_all.sh <test binary> [how many at once]
# Does not touch the real screen, sound or clipboard. Exits non-zero if any fails
P=$(realpath "$1") || exit 2
[ -x "$P" ] || { echo "Missing $P"; exit 2; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
unset PONTELLA_HYPRLAND_LIVE # run the display test directly, never in the unattended suite
export P T QT_QPA_PLATFORM=offscreen
L=$("$P" -functions 2>&1 | tr -d '()\r' | sed 's/^windows$/windows:normal\nwindows:long\nwindows:es\nwindows:es-long\nwindows:pt_BR\nwindows:zh_CN\nwindows:zh_TW\nwindows:ja\nwindows:de\nwindows:de-long\nwindows:fr\nwindows:ru\nwindows:ru-long/')
N=$(wc -l <<< "$L")
[ "$N" -gt 40 ] || { echo "Only $N tests found:"; echo "$L"; exit 2; }
run_one() {
  local f=$T/${1/:/-}.txt o=$T/${1/:/-}.log
  # On Windows the program has no console
  if [ "$OS" = Windows_NT ]; then timeout 100 "$P" "$1" -o "$(cygpath -m "$f")",txt > "$o" 2>&1; else timeout 100 "$P" "$1" > "$f" 2>&1; fi
  local r=$?
  [ $r = 0 ] && grep -q '^Totals:.* 0 failed' "$f" && return
  { echo "== $1 (exit $r)"; tail -n 60 "$f"; [ -f "$o" ] && tail -n 20 "$o"; } > "$T/$BASHPID.fail"
}
export -f run_one
xargs -P"${2:-2}" -I{} bash -c 'run_one {}' <<< "$L"
cat "$T"/*.txt | grep -hE '^(SKIP|QINFO)' | sort -u
if compgen -G "$T/*.fail" > /dev/null; then cat "$T"/*.fail; echo "$(ls "$T"/*.fail | wc -l) of $N failed"; exit 1; fi
echo "All $N passed"
