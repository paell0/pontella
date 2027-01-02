#!/bin/bash
# Signs a release's packages so Pontella can auto-update. Usage: sign.sh <folder with packages>
# Writes update.json there, to be uploaded to the release alongside them. The private key never goes in the repo: PONTELLA_PRIVATE_KEY sets
# its path (otherwise ~/.pontella-firma/firma.key). If lost, existing users will have to install the next version by hand.
set -e
K=${PONTELLA_PRIVATE_KEY:-${PONTELLA_CLAVE_PRIVADA:-$HOME/.pontella-firma/firma.key}}; A=$(cd "$(dirname "$0")/.." && pwd); cd "${1:?Usage: sign.sh <folder>}"
V=${PONTELLA_VERSION:-$(sed -n 's/^project(pontella VERSION \([0-9.]*\).*/\1/p' "$A/CMakeLists.txt")}
# The app's public key must match the signing key
P=$(openssl pkey -in "$K" -pubout -outform DER | tail -c 32 | od -An -tx1 | tr -d ' \n')
[ -n "${PONTELLA_PRIVATE_KEY:-$PONTELLA_CLAVE_PRIVADA}" ] || grep -q "\"$P\"" "$A/src/signature.h" || { echo "That key does not match src/signature.h."; exit 1; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
n=0; echo "{\"version\": \"$V\", \"paquetes\": {" > "$T/j"
for f in *; do
  case "$f" in
    *"$V"-Windows-x64-installer.exe) s=windows ;;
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
[ $n -gt 0 ] || { echo "No packages found for $V."; exit 1; }
printf '\n}}\n' >> "$T/j"; cp "$T/j" update.json
# Older clients request the original URL. Keep the two manifests byte-identical.
cp "$T/j" actualizar.json
[ $n = 4 ] || echo "Warning: only $n of 4 packages found."
