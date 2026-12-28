#!/bin/bash
# Hace el paquete de Ubuntu o Debian, como usuario normal. Uso: ./hacer-deb.sh [carpeta de salida]
# Las bibliotecas cambian de nombre entre versiones: hay que ejecutarlo en cada una (24.04 y 26.04), y el paquete solo vale para ella.
set -e; umask 022
S=$(realpath "${1:-.}"); cd "$(dirname "$0")"
. /etc/os-release
V=$(sed -n 's/^project(pontella VERSION \([0-9.]*\).*/\1/p' ../CMakeLists.txt)+$ID$VERSION_ID
A=$(dpkg --print-architecture)
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
R=$T/pontella; mkdir -p "$R/DEBIAN" "$T/debian"

K=OFF; dpkg --compare-versions "$VERSION_ID" ge 26.04 && K=ON # la 24.04 no tiene Plasma 6
cmake -S .. -B "$T/c" -G Ninja -DCMAKE_BUILD_TYPE=Release -DPONTELLA_PRUEBAS=OFF -DCMAKE_SKIP_RPATH=ON -DPONTELLA_EXIGE_KDE=$K >/dev/null
ninja -C "$T/c" pontella
CFLAGS="-O2 -D_FORTIFY_SOURCE=2 -fstack-protector-strong" LDFLAGS="-Wl,-z,relro,-z,now" ./montar.sh "$T/c" "$R"
install -d "$R/usr/share/doc/pontella"
cat > "$R/usr/share/doc/pontella/copyright" <<'A'
Format: https://www.debian.org/doc/packaging-manuals/copyright-format/1.0/
Upstream-Name: Pontella
Source: https://github.com/paell0/Pontella

Files: *
Copyright: 2026 paell0
License: GPL-3.0-or-later
 Pontella is free software: you can redistribute it and/or modify it under the terms of
 the GNU General Public License as published by the Free Software Foundation, either
 version 3 of the License, or (at your option) any later version. It comes with no warranty.
 .
 On Debian systems, the full text is in /usr/share/common-licenses/GPL-3.
A
strip --strip-unneeded "$R/usr/bin/pontella" "$R"/usr/lib/pontella/pontella-{wifi,dosctrl,camara,actualizar}

# Las bibliotecas enlazadas las averigua dpkg-shlibdeps; a mano va lo que se carga o se llama en marcha
printf 'Source: pontella\n\nPackage: pontella\nArchitecture: any\n' > "$T/debian/control"
D=$(cd "$T" && dpkg-shlibdeps -O pontella/usr/bin/pontella pontella/usr/lib/pontella/pontella-{wifi,dosctrl,camara,actualizar} | sed -n 's/^shlibs:Depends=//p')
[ -n "$D" ] || { echo "No se han podido averiguar las dependencias."; exit 1; }
N=v4l2loopback-dkms
if [ $K = ON ]; then N+=", libkscreen-bin"; else echo "Aviso: sin las piezas de KDE; en Plasma podrá prestar, pero no usar."; fi
cat > "$R/DEBIAN/control" <<A
Package: pontella
Version: $V
Architecture: $A
Maintainer: Pontella <pontella@localhost>
Installed-Size: $(du -sk "$R/usr" | cut -f1)
Section: net
Priority: optional
Depends: $D, libssl3t64 | libssl3, qt6-wayland, pkexec, ca-certificates, libpipewire-0.3-modules, libspa-0.2-modules, wireplumber, udev, kmod, iproute2, libcap2-bin, hicolor-icon-theme
Recommends: $N
Description: Usa los monitores, el teclado y el ratón de otro equipo
 Une dos equipos de la misma red, con Windows o Linux: uno presta sus
 monitores, teclado, ratón, cámara y sonido, y el otro los usa.
A
cat > "$R/DEBIAN/postinst" <<'A'
#!/bin/sh
set -e
if [ "$1" = configure ]; then /usr/lib/pontella/pontella-sistema poner; fi
A
cat > "$R/DEBIAN/prerm" <<'A'
#!/bin/sh
set -e
if [ "$1" = remove ]; then /usr/lib/pontella/pontella-sistema quitar; fi
A
cat > "$R/DEBIAN/postrm" <<'A'
#!/bin/sh
set -e
if [ "$1" = remove ]; then udevadm control --reload 2>/dev/null || true; fi
A
chmod 755 "$R"/DEBIAN/{postinst,prerm,postrm}
dpkg-deb --root-owner-group --build "$R" "$S/pontella_${V}_$A.deb"
