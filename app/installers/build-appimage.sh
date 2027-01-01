#!/bin/bash
# Run in a disposable Ubuntu container, from the repository root.
set -euo pipefail
export DEBIAN_FRONTEND=noninteractive
source /etc/os-release
case "$VERSION_ID" in
    22.04)
        kde=OFF
        extra=(python3-pip libxkbcommon-x11-0 libxcb-cursor0 libxcb-icccm4 libxcb-image0 libxcb-keysyms1
               libxcb-render-util0 libxcb-randr0 libxcb-shape0 libxcb-xfixes0 libxcb-sync1 libxcb-xinerama0
               libfontconfig1 libdbus-1-3 libgl-dev libegl-dev libxkbcommon-dev libx11-dev libsm6 libice6 libxrender1 libxext6 libxi6 libglib2.0-0 libxcb-util1 libx11-xcb1 libxcb-xkb1)
        ;;
    26.04)
        kde=ON
        extra=(qt6-base-dev qt6-base-private-dev libqt6opengl6-dev qt6-wayland
               extra-cmake-modules libkf6guiaddons-dev plasma-wayland-protocols libxkbcommon-dev)
        ;;
    *) exit 2 ;;
esac
apt-get update -q
apt-get install -qy --no-install-recommends build-essential cmake ninja-build pkg-config curl ca-certificates \
    libssl-dev libavcodec-dev libswscale-dev libpipewire-0.3-dev libwayland-dev wayland-protocols \
    squashfs-tools fonts-dejavu-core "${extra[@]}"
if [[ $kde == OFF ]]; then
    # Jammy ships Qt 6.2. Use a newer Qt built against a compatible glibc.
    python3 -m pip install 'aqtinstall==3.3.0'
    aqt install-qt linux desktop 6.7.3 linux_gcc_64 -O /opt/qt --archives qtbase qtwayland qtdeclarative icu
    export CMAKE_PREFIX_PATH=/opt/qt/6.7.3/gcc_64
    export QMAKE="$CMAKE_PREFIX_PATH/bin/qmake"
    export LD_LIBRARY_PATH="$CMAKE_PREFIX_PATH/lib"
fi
cmake -S app -B /tmp/build -G Ninja -DPONTELLA_REQUIRE_KDE=$kde -DPONTELLA_HYPRLAND=$kde
ninja -C /tmp/build -j 3
bash app/tests/run_all.sh /tmp/build/tests 3
bash app/installers/appimage.sh /tmp/build out
