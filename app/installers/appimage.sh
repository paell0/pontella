#!/bin/bash
# Build on x86_64 Ubuntu 22.04 or 26.04, after compiling Pontella.
set -euo pipefail
app=$(cd "$(dirname "$0")/.." && pwd)
exe=$(realpath "$1/pontella")
mkdir -p "$2"
out=$(realpath "$2")
source /etc/os-release
v=$(awk '/^project\(pontella VERSION/ {print $3}' "$app/CMakeLists.txt")
case "$VERSION_ID" in
    22.04) suffix=x86_64 ;;
    26.04) suffix=x86_64_26.04 ;;
    *) echo "Use the Ubuntu 22.04 or 26.04 build environment" >&2; exit 1 ;;
esac
image="$out/Pontella-$v-$suffix.AppImage"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd "$tmp"
if [[ -n ${APPIMAGE_RUNTIME:-} ]]; then
    cp "$APPIMAGE_RUNTIME" runtime
else
    curl -fsSL --retry 3 -H 'Accept: application/octet-stream' \
        https://api.github.com/repos/AppImage/type2-runtime/releases/assets/657374641 -o runtime
fi
echo '617aa77314d57c8b8e4fae9c3f0b35af7b30d5529cb69e98f64f92510ed98a46  runtime' | sha256sum -c -
mkdir -p root/usr/{bin,lib,plugins,licenses}
install -m755 "$exe" root/usr/bin/pontella
strip root/usr/bin/pontella
cp "$app/../LICENSE" root/usr/licenses/Pontella.txt
sed 's|^Exec=.*|Exec=pontella|;s|^Icon=.*|Icon=pontella|' "$app/installers/io.github.paell0.Pontella.desktop" > root/pontella.desktop
cp "$app/icons/pontella-256.png" root/pontella.png
ln -s pontella.png root/.DirIcon
plugins=$("${QMAKE:-qmake6}" -query QT_INSTALL_PLUGINS)
for group in platforms tls imageformats wayland-shell-integration wayland-decoration-client wayland-graphics-integration-client; do
    mkdir -p "root/usr/plugins/$group"
    for plugin in "$plugins/$group/"*.so; do
        [[ -f $plugin ]] || continue
        case "$group/${plugin##*/}" in
            platforms/libqxcb.so|platforms/libqwayland*|platforms/libqoffscreen.so|tls/libqopensslbackend.so|imageformats/*|wayland-*/*) cp "$plugin" "root/usr/plugins/$group/" ;;
        esac
    done
done
compgen -G 'root/usr/plugins/platforms/libqwayland*.so' >/dev/null
test -s root/usr/plugins/platforms/libqxcb.so
test -s root/usr/plugins/tls/libqopensslbackend.so
printf '[Paths]\nPrefix=..\nPlugins=plugins\n' > root/usr/bin/qt.conf
# Leave glibc and the graphics driver stack to the host.
ldd root/usr/bin/pontella root/usr/plugins/*/*.so /usr/lib/x86_64-linux-gnu/libssl.so.3 > deps
if grep 'not found' deps; then exit 1; fi
{ awk '$2 == "=>" && $3 ~ /^\// {print $3}' deps; echo /usr/lib/x86_64-linux-gnu/libssl.so.3; } | sort -u > paths
while read -r lib; do
    case "${lib##*/}" in
        libc.so.*|libpthread.*|libdl.*|librt.*|libm.so.*|libmvec.*|libresolv.*|libutil.*|libGL*|libEGL*|libdrm*|libgbm*|libvulkan*|libwayland-*|libstdc++.*|libgcc_s.*) continue ;;
    esac
    cp -L "$lib" root/usr/lib/
done < paths
# Include distro copyright notices for the bundled libraries and Qt plugins.
dpkg-query -S /usr/lib/x86_64-linux-gnu/'*.so*' > owners
awk -F ': ' 'NR==FNR {n=split($0,b,"/"); want[b[n]]=1; next}
    {n=split($2,b,"/"); if(b[n] in want) {split($1,a,":"); print a[1]}}' \
    <(find root/usr/lib root/usr/plugins -type f) owners | sort -u | while read -r pkg; do
    src="/usr/share/doc/$pkg/copyright"
    if [[ -f $src ]]; then cp -L "$src" "root/usr/licenses/$pkg.txt"; fi
done
cat > root/AppRun <<'RUN'
#!/bin/sh
set -eu
umask 077
export PONTELLA_APPIMAGE="${APPIMAGE:?}"
export LD_LIBRARY_PATH="$APPDIR/usr/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
unset QT_PLUGIN_PATH QT_QPA_PLATFORM_PLUGIN_PATH
# Keep native Wayland input when both Xwayland and Wayland are available.
if [ -n "${WAYLAND_DISPLAY:-}" ] && [ -z "${QT_QPA_PLATFORM:-}" ]; then
    export QT_QPA_PLATFORM='wayland;xcb'
fi
exec "$APPDIR/usr/bin/pontella" "$@"
RUN
chmod +x root/AppRun
if [[ $VERSION_ID == 22.04 ]]; then
    # Check every bundled ELF, including libraries loaded only when opening a session.
    newest=$(readelf --version-info root/usr/bin/pontella root/usr/lib/* root/usr/plugins/*/*.so |
        grep -oE 'GLIBC_[0-9]+(\.[0-9]+)+' | sort -Vu | tail -1)
    echo "Highest required glibc symbol: $newest"
    dpkg --compare-versions "${newest#GLIBC_}" le 2.35
fi
mksquashfs root root.squashfs -noappend -all-root -comp zstd -no-progress -quiet
cat runtime root.squashfs > image
chmod +x image
QT_QPA_PLATFORM=offscreen ./image --appimage-extract-and-run --lang en --check | grep '^encryption: openssl, OpenSSL 3'
mv image "$image"
(cd "$out" && sha256sum "${image##*/}" > "$image.sha256")
