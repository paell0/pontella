#!/bin/bash
# Pasa todas las pruebas, cada una en su proceso y varias a la vez. Uso: todas.sh <programa de pruebas> [cuántas a la vez]
# No toca la pantalla, el sonido ni el portapapeles de verdad. Termina con error si falla alguna
P=$(realpath "$1") || exit 2
[ -x "$P" ] || { echo "No está $P"; exit 2; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
export P T QT_QPA_PLATFORM=offscreen
L=$("$P" -functions 2>&1 | tr -d '()\r' | sed 's/^ventanas$/ventanas:normal\nventanas:largo\nventanas:en\nventanas:en-largo/')
N=$(wc -l <<< "$L")
[ "$N" -gt 40 ] || { echo "Solo salen $N pruebas:"; echo "$L"; exit 2; }
una() {
  local f=$T/${1/:/-}.txt o=$T/${1/:/-}.log
  # En Windows el programa no tiene consola
  if [ "$OS" = Windows_NT ]; then timeout 100 "$P" "$1" -o "$(cygpath -m "$f")",txt > "$o" 2>&1; else timeout 100 "$P" "$1" > "$f" 2>&1; fi
  local r=$?
  [ $r = 0 ] && grep -q '^Totals:.* 0 failed' "$f" && return
  { echo "== $1 (código $r)"; tail -n 60 "$f"; [ -f "$o" ] && tail -n 20 "$o"; } > "$T/$BASHPID.mal"
}
export -f una
xargs -P"${2:-2}" -I{} bash -c 'una {}' <<< "$L"
cat "$T"/*.txt | grep -hE '^(SKIP|QINFO)' | sort -u
if compgen -G "$T/*.mal" > /dev/null; then cat "$T"/*.mal; echo "Fallan $(ls "$T"/*.mal | wc -l) de $N"; exit 1; fi
echo "Bien las $N"
