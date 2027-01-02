#!/bin/bash
# Invoked in a disposable Arch container on a GitHub-hosted Linux runner.
set -euo pipefail
pacman -Syu --noconfirm --needed base-devel cmake ninja qt6-base qt6-wayland openssl \
    pipewire libpipewire ffmpeg kguiaddons extra-cmake-modules wayland-protocols \
    libxkbcommon hyprland wl-clipboard kwin dbus mesa ttf-dejavu iproute2 \
    linux kmod cpio mkinitcpio-busybox qemu-system-x86 qemu-hw-display-virtio-gpu \
    qemu-hw-display-virtio-gpu-pci qemu-hw-display-virtio-gpu-pci-gl \
    qemu-hw-display-virtio-gpu-gl qemu-ui-sdl qemu-ui-opengl xorg-server-xvfb xorg-xauth
useradd -m builder
cd /home/builder
cp -r /src/app /src/.github .
chown -R builder:builder app .github
# No privileged container or host display. Only the VM needs hardware acceleration.
setpriv --reuid=builder --regid=builder --groups="$(stat -c %g /dev/kvm)" \
    env HOME=/home/builder bash -ec '
        cmake -S app -B build -G Ninja -DPONTELLA_HYPRLAND=ON
        ninja -C build -j4
        bash app/tests/run_all.sh build/tests 3
        bash .github/ci/hypr-vm.sh
    '
