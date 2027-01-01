#!/bin/bash
# pontella-system poner|quitar: setup the package cannot ship as plain files. Called by the package manager as root.
# Idempotent: needed if v4l2loopback is installed after Pontella, or to open the firewall on another network.
D=/usr/lib/pontella G=/var/lib/pontella
M=/etc/modprobe.d/pontella.conf L=/etc/modules-load.d/pontella.conf
[ "$(id -u)" = 0 ] || { echo "Run this with sudo."; exit 1; }
active() { command -v ufw >/dev/null && LC_ALL=C ufw status 2>/dev/null | grep -q '^Status: active'; }
networks() { ip -o -4 route show scope link | awk '$1 ~ /^(10|192\.168|172\.(1[6-9]|2[0-9]|3[01]))\./ && $3 !~ /^(docker|virbr|veth|br-|tun|wg)/ {print $1}' | sort -u; }
# Only remove this package's symlinks, not anything another tool wrote
remove_camera() { local f; for f in "$M" "$L"; do [[ $(readlink "$f") = "$D"/* ]] && rm -f "$f"; done; }

case "$1" in
poner)
  setcap cap_net_admin=ep $D/pontella-wifi || echo "Pontella: Wi-Fi power saving cannot be disabled."
  { chgrp input $D/pontella-bothctrl && chmod 2755 $D/pontella-bothctrl; } || echo "Pontella: switching with both Ctrl keys will not work."
  { chgrp video $D/pontella-camera && chmod 2755 $D/pontella-camera; } || echo "Pontella: the virtual camera cannot be announced."
  udevadm control --reload 2>/dev/null

  # v4l2loopback only supports one configuration: if another program already configured it (earlier Puente, OBS), don't overwrite it
  other=$(grep -ls '^options v4l2loopback' /etc/modprobe.d/*.conf /usr/lib/modprobe.d/*.conf | grep -vx "$M")
  if [ -n "$other" ]; then remove_camera; echo "Pontella: virtual camera is already configured in $other: leaving it untouched."
  # When installed together, the module may be unloaded and not built yet
  elif ! compgen -G '/usr/src/v4l2loopback-*' >/dev/null && ! modinfo v4l2loopback >/dev/null 2>&1; then
    remove_camera; echo "Pontella: no virtual camera. To enable it, install v4l2loopback-dkms and run: sudo $D/pontella-system poner"
  else
    [ -e "$M" ] || ln -sf $D/modprobe.conf "$M"
    [ -e "$L" ] || ln -sf $D/modules-load.conf "$L"
    if [ -d /sys/module/v4l2loopback ]; then udevadm trigger --action=change /sys/devices/virtual/video4linux/* 2>/dev/null
    elif ! modprobe v4l2loopback 2>/dev/null; then echo "Pontella: the virtual camera will be ready after reboot. If it doesn't appear under Secure Boot, the module must be signed."; fi
  fi

  # Record what we open so we remove the exact same rules even if the network changes
  if active; then
    mkdir -p $G; touch $G/ufw
    for r in $(networks); do
      for p in tcp udp; do ufw allow from "$r" to any port 47810 proto $p comment Pontella >/dev/null; done
      grep -qxF "$r" $G/ufw || echo "$r" >> $G/ufw
    done
  fi ;;
quitar)
  remove_camera
  if [ -f $G/ufw ] && command -v ufw >/dev/null; then
    while read -r r; do for p in tcp udp; do ufw delete allow from "$r" to any port 47810 proto $p >/dev/null </dev/null; done; done < $G/ufw
  fi
  rm -rf $G ;;
*) echo "Usage: pontella-system poner|quitar"; exit 2 ;;
esac
exit 0 # none of this should stop Pontella from installing or uninstalling
