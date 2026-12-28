#!/bin/bash
# Pone en <destino> los archivos del paquete de Linux. Uso: montar.sh <compilado> <destino>. Lo usan hacer-deb.sh y PKGBUILD.
set -e; cd "$(dirname "$0")"
P="$2/usr/lib/pontella"
install -Dm755 "$1/pontella" "$2/usr/bin/pontella"
install -d "$P"
read -ra C <<< "${CFLAGS:--O2} -Wall ${LDFLAGS:-}"
"${CC:-cc}" "${C[@]}" -o "$P/pontella-wifi" ../src/wifi.c
"${CC:-cc}" "${C[@]}" -o "$P/pontella-dosctrl" ../src/dosctrl.c
"${CC:-cc}" "${C[@]}" -o "$P/pontella-camara" camara.c
V=$(sed -n 's/^project(pontella VERSION \([0-9.]*\).*/\1/p' ../CMakeLists.txt)
"${CC:-cc}" "${C[@]}" "-DPONTELLA_VERSION=\"$V\"" -o "$P/pontella-actualizar" actualizar.c -lcrypto
install -Dm644 io.github.paell0.pontella.policy "$2/usr/share/polkit-1/actions/io.github.paell0.pontella.policy"
install -m755 sistema.sh "$P/pontella-sistema"
echo 'options v4l2loopback devices=1 video_nr=10 card_label="Pontella" exclusive_caps=1' > "$P/modprobe.conf"
echo v4l2loopback > "$P/modules-load.conf"
chmod 644 "$P"/*.conf
install -Dm644 70-pontella-camara.rules "$2/usr/lib/udev/rules.d/70-pontella-camara.rules"
install -Dm644 io.github.paell0.Pontella.desktop "$2/usr/share/applications/io.github.paell0.Pontella.desktop"
for n in 16 24 32 48 256; do install -Dm644 ../iconos/pontella-$n.png "$2/usr/share/icons/hicolor/${n}x$n/apps/io.github.paell0.Pontella.png"; done
