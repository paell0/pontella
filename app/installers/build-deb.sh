#!/bin/bash
# Builds the Ubuntu or Debian package, as a regular user. Usage: ./build-deb.sh [output folder]
# Library names change between releases: run it on each one (24.04 and 26.04), and each package only works on that release.
set -e; umask 022
S=$(realpath "${1:-.}"); cd "$(dirname "$0")"
. /etc/os-release
V=$(sed -n 's/^project(pontella VERSION \([0-9.]*\).*/\1/p' ../CMakeLists.txt)+$ID$VERSION_ID
A=$(dpkg --print-architecture)
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
R=$T/pontella; mkdir -p "$R/DEBIAN" "$T/debian"

K=OFF; dpkg --compare-versions "$VERSION_ID" ge 26.04 && K=ON # 24.04 does not have Plasma 6
H=${PONTELLA_HYPRLAND:-OFF}
U=${PONTELLA_RELEASES_URL:-https://github.com/paell0/pontella/releases}
cmake -S .. -B "$T/c" -G Ninja -DCMAKE_BUILD_TYPE=Release -DPONTELLA_TESTS=OFF -DCMAKE_SKIP_RPATH=ON -DPONTELLA_REQUIRE_KDE=$K -DPONTELLA_HYPRLAND=$H -DPONTELLA_RELEASES_URL="$U" >/dev/null
ninja -C "$T/c" pontella
CFLAGS="-O2 -D_FORTIFY_SOURCE=2 -fstack-protector-strong" LDFLAGS="-Wl,-z,relro,-z,now" ./stage.sh "$T/c" "$R"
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

# Linked libraries are found by dpkg-shlibdeps; runtime-loaded or invoked tools are listed manually
printf 'Source: pontella\n\nPackage: pontella\nArchitecture: any\n' > "$T/debian/control"
D=$(cd "$T" && dpkg-shlibdeps -O pontella/usr/bin/pontella pontella/usr/lib/pontella/pontella-{wifi,dosctrl,camara,actualizar} | sed -n 's/^shlibs:Depends=//p')
[ -n "$D" ] || { echo "Could not determine library dependencies."; exit 1; }
N=v4l2loopback-dkms
if [ $K = ON ]; then N+=", libkscreen-bin"; else echo "Warning: built without KDE support; on Plasma it can lend but not use."; fi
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
Description: Use the monitors, keyboard and mouse of another computer
 Connects two computers on the same network, running Windows or Linux: one
 lends its monitors, keyboard, mouse, camera and sound, and the other uses them.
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
