#!/bin/bash
# Runs all tests, each in its own process and several in parallel. Usage: run_all.sh <test binary> [how many at once]
# Does not touch the real screen, sound or clipboard. Exits non-zero if any fails
run_one() {
  local f=$T/${1/:/-}.txt o=$T/${1/:/-}.log
  # On Windows the program has no console
  if [ "$OS" = Windows_NT ]; then timeout 100 "$P" "$1" -o "$(cygpath -m "$f")",txt > "$o" 2>&1
  elif [[ $OSTYPE != darwin* ]]; then timeout 100 "$P" "$1" > "$f" 2>&1
  else
    # macOS ships Perl but no GNU timeout.
    /usr/bin/perl -e 'alarm 100; exec @ARGV or die $!' "$P" "$1" > "$f" 2>&1
  fi
  local r=$?
  [ $r = 0 ] && grep -q '^Totals:.* 0 failed' "$f" && return
  { echo "== $1 (exit $r)"; cat "$f"; [ -f "$o" ] && tail -n 20 "$o"; } > "$f.fail"
  return 0 # report all failures together after xargs finishes
}
if [ "$1" = --one ]; then
  run_one "$2"
  exit $?
fi
P=$(realpath "$1") || exit 2
[ -x "$P" ] || { echo "Missing $P"; exit 2; }
T=$(mktemp -d) || exit 2; trap 'rm -rf "$T"' EXIT
export P T QT_QPA_PLATFORM=offscreen
tags=$("$P" -datatags) || exit 2
# Split the long UI test by locale. Keep all data rows of other tests together.
L=$(printf '%s\n' "$tags" | tr -d '\r' | awk '
  $1 == "Tests" && $2 == "windows" { print $2 ":" $3; next }
  $1 == "Tests" && !seen[$2]++ { print $2 }
')
N=$(wc -l <<< "$L")
[ "$(grep -c '^windows:' <<< "$L")" -ge 13 ] && [ "$N" -gt 40 ] || { echo "Only $N tests found:"; echo "$L"; exit 2; }
# Keep the event-loop latency probes away from other CPU-heavy tests on Intel Macs.
if [[ $OSTYPE == darwin* && $(uname -m) == x86_64 ]]; then
  for probe in largeChannel filesTransfer; do
    grep -qx "$probe" <<< "$L" || exit 2
    run_one "$probe"
  done
  L=$(grep -vxE 'largeChannel|filesTransfer' <<< "$L")
fi
xargs -P"${2:-2}" -I{} bash "$0" --one '{}' <<< "$L" || exit 1
count=$(find "$T" -name '*.txt' | wc -l)
[ "$count" -eq "$N" ] || { echo "Only $count of $N logs produced"; exit 1; }
cat "$T"/*.txt | grep -hE '^(SKIP|QINFO)' | sort -u
if compgen -G "$T/*.fail" > /dev/null; then cat "$T"/*.fail; echo "$(ls "$T"/*.fail | wc -l) of $N failed"; exit 1; fi
echo "All $N passed"
