#!/bin/bash
# Stages the Linux package files into <destination>. Usage: stage.sh <build> <destination>. Used by build-deb.sh and PKGBUILD.
set -e; cd "$(dirname "$0")"
P="$2/usr/lib/pontella"
install -Dm755 "$1/pontella" "$2/usr/bin/pontella"
install -d "$P"
read -ra C <<< "${CFLAGS:--O2} -Wall ${LDFLAGS:-}"
"${CC:-cc}" "${C[@]}" -o "$P/pontella-wifi" ../src/wifi.c
"${CC:-cc}" "${C[@]}" -o "$P/pontella-bothctrl" ../src/bothctrl.c
"${CC:-cc}" "${C[@]}" -o "$P/pontella-camera" camera.c
V=$(sed -n 's/^project(pontella VERSION \([0-9.]*\).*/\1/p' ../CMakeLists.txt)
"${CC:-cc}" "${C[@]}" "-DPONTELLA_VERSION=\"$V\"" -o "$P/pontella-update" update.c -lcrypto
install -Dm644 io.github.paell0.pontella.policy "$2/usr/share/polkit-1/actions/io.github.paell0.pontella.policy"
install -m755 system.sh "$P/pontella-system"
echo 'options v4l2loopback devices=1 video_nr=10 card_label="Pontella" exclusive_caps=1' > "$P/modprobe.conf"
echo v4l2loopback > "$P/modules-load.conf"
chmod 644 "$P"/*.conf
install -Dm644 70-pontella-camera.rules "$2/usr/lib/udev/rules.d/70-pontella-camera.rules"
install -Dm644 io.github.paell0.Pontella.desktop "$2/usr/share/applications/io.github.paell0.Pontella.desktop"
for n in 16 24 32 48 256; do install -Dm644 ../icons/pontella-$n.png "$2/usr/share/icons/hicolor/${n}x$n/apps/io.github.paell0.Pontella.png"; done
