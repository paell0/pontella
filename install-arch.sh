#!/bin/bash
# Arch side, as user: builds and installs the service. What needs root is in install-system.sh
set -e; cd "$(dirname "$0")"
[ -f ~/.config/tahoe/puente/arch.key ] || ./certificates.sh
cmake -S arch -B ~/.cache/tahoe-puente -G Ninja >/dev/null; ninja -C ~/.cache/tahoe-puente >/dev/null
install -Dm755 ~/.cache/tahoe-puente/tahoe-puente ~/.local/bin/tahoe-puente.n; mv -f ~/.local/bin/tahoe-puente{.n,}
# KWin only lets programs listed here create displays and move the pointer
sed "s|/home/edu|$HOME|" arch/legacy.desktop > ~/.local/share/applications/org.tahoe.puente.desktop
# The menu only rescans apps if the directory changes (rewriting a file isn't enough) and each desktop has its own cache: rebuild the session's
touch ~/.local/share/applications; systemd-run -q --user --wait --collect kbuildsycoca6 2>/dev/null || true
cat > ~/.config/systemd/user/tahoe-puente.service <<S
[Unit]
Description=Puente: monitores, teclado, ratón y cámara del PC
PartOf=graphical-session.target
After=graphical-session.target
[Service]
ExecStart=%h/.local/bin/tahoe-puente
Restart=on-failure
RestartSec=3
[Install]
WantedBy=graphical-session.target
S
# The Camera app from arch-tahoe uses the PC's camera while connected
mkdir -p ~/.config/tahoe; echo org.tahoe.Puente > ~/.config/tahoe/camara-externa
systemctl --user daemon-reload; systemctl --user enable -q tahoe-puente; systemctl --user restart tahoe-puente
if command -v go >/dev/null; then (cd windows; GOOS=windows CGO_ENABLED=0 go build -trimpath -ldflags "-H windowsgui -s -w" -o ~/.cache/tahoe-puente/Puente.exe .); fi
