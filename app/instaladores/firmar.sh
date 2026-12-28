#!/bin/bash
# Firma los paquetes de una versión para que Pontella se actualice sola. Uso: firmar.sh <carpeta con los paquetes>
# Deja en ella actualizar.json, que se sube a la release con lo demás. La clave privada nunca va en el proyecto: PONTELLA_CLAVE_PRIVADA dice
# dónde está (si no, ~/.pontella-firma/firma.key). Si se pierde, quien ya tenga Pontella tendrá que instalar a mano la siguiente versión.
set -e
K=${PONTELLA_CLAVE_PRIVADA:-$HOME/.pontella-firma/firma.key}; A=$(cd "$(dirname "$0")/.." && pwd); cd "${1:?Uso: firmar.sh <carpeta>}"
V=${PONTELLA_VERSION:-$(sed -n 's/^project(pontella VERSION \([0-9.]*\).*/\1/p' "$A/CMakeLists.txt")}
# La de la aplicación tiene que ser la pareja de la que firma
P=$(openssl pkey -in "$K" -pubout -outform DER | tail -c 32 | od -An -tx1 | tr -d ' \n')
[ -n "$PONTELLA_CLAVE_PRIVADA" ] || grep -q "\"$P\"" "$A/src/firma.h" || { echo "Esa clave no es la de src/firma.h."; exit 1; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
n=0; echo "{\"version\": \"$V\", \"paquetes\": {" > "$T/j"
for f in *; do
  case "$f" in
    *"$V"*instalador.exe) s=windows ;;
    *"$V"*ubuntu24.04*.deb) s=ubuntu24.04 ;;
    *"$V"*ubuntu26.04*.deb) s=ubuntu26.04 ;;
    *"$V"*.pkg.tar.zst) s=arch ;;
    *) continue ;;
  esac
  h=$(sha256sum < "$f" | cut -c1-64)
  printf 'pontella-actualizacion\n%s\n%s\n%s\n' "$V" "$s" "$h" > "$T/t"
  openssl pkeyutl -sign -rawin -inkey "$K" -in "$T/t" -out "$T/f"
  [ $n = 0 ] || echo , >> "$T/j"
  printf '  "%s": {"nombre": "%s", "bytes": %s, "sha256": "%s", "firma": "%s"}' "$s" "$f" "$(wc -c < "$f" | tr -d ' ')" "$h" "$(od -An -tx1 -v "$T/f" | tr -d ' \n')" >> "$T/j"
  n=$((n+1)); echo "$s: $f"
done
[ $n -gt 0 ] || { echo "No hay paquetes de la $V."; exit 1; }
printf '\n}}\n' >> "$T/j"; cp "$T/j" actualizar.json
[ $n = 4 ] || echo "Aviso: solo hay $n paquetes de 4."
