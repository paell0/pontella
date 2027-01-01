#!/bin/bash
# Self-contained build.
set -euo pipefail
source "$(dirname "$0")/env.sh"
ver=$(plutil -extract CFBundleShortVersionString raw "$BUILD/Pontella.app/Contents/Info.plist")
out=${1:-"$APP/../dist/$ver"}
mkdir -p "$out"
out=$(cd "$out" && pwd)
dmg="Pontella-$ver-macOS-$ARCH.dmg"
zip="${dmg%.dmg}-portable.zip"
for item in Pontella.app "$dmg" "$dmg.sha256" "$zip" "$zip.sha256"; do
    if [[ -e "$out/$item" || -L "$out/$item" ]]; then
        echo "A copy already exists in $out. Choose another output directory." >&2
        exit 1
    fi
done
tmp=$(mktemp -d "$out/.pontella-XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
cmake --install "$BUILD" --prefix "$tmp/image"
app="$tmp/image/Pontella.app"
f="$app/Contents/Frameworks"
p="$app/Contents/PlugIns"
r="$app/Contents/Resources"
exe="$app/Contents/MacOS/Pontella"
[[ "$(plutil -extract CFBundleShortVersionString raw "$app/Contents/Info.plist")" == "$ver" ]]
find "$app" -type f \( -name '.DS_Store' -o -name '._*' \) -delete
plutil -lint "$r"/*.lproj/InfoPlist.strings
mkdir -p "$f" "$r/Licenses"
cp -X "$APP/installers/licenses/"{Apache-2.0,GPL-3.0,LGPL-3.0}.txt "$r/Licenses/"
cp -X "$APP/macos/THIRD-PARTY.txt" "$r/Licenses/"
echo '[Paths]' > "$r/qt.conf"

# The Qt SDK is universal. Keep this chip's slice of each required library.
for name in QtCore QtDBus QtGui QtNetwork QtWidgets; do
    original="$QT/lib/$name.framework/Versions/A"
    dest="$f/$name.framework"
    mkdir -p "$dest/Versions/A/Resources"
    cp -X "$original/Resources/Info.plist" "$dest/Versions/A/Resources/"
    if [[ -f "$original/Resources/PrivacyInfo.xcprivacy" ]]; then
        cp -X "$original/Resources/PrivacyInfo.xcprivacy" "$dest/Versions/A/Resources/"
    fi
    lipo "$original/$name" -thin "$ARCH" -output "$dest/Versions/A/$name"
    ln -s A "$dest/Versions/Current"
    ln -s Versions/Current/Resources "$dest/Resources"
    ln -s "Versions/Current/$name" "$dest/$name"
    codesign --force --sign - "$dest"
done
for plugin in platforms/libqcocoa styles/libqmacstyle tls/libqopensslbackend \
              imageformats/libqjpeg imageformats/libqgif imageformats/libqico \
              networkinformation/libqapplenetworkinformation; do
    mkdir -p "$p/${plugin%/*}"
    lipo "$QT/plugins/$plugin.dylib" -thin "$ARCH" -output "$p/$plugin.dylib"
    codesign --force --sign - "$p/$plugin.dylib"
done
for lib in libcrypto.3 libssl.3 libavcodec.62 libavutil.60 libswscale.9; do
    cp -XL "$DEPS/lib/$lib.dylib" "$f/"
    strip -x "$f/$lib.dylib"
    codesign --force --sign - "$f/$lib.dylib"
done
strip -x "$exe"
codesign --force --sign - "$app"
codesign --verify --deep --strict --verbose=2 "$app"
for bin in "$exe" "$f/"*.dylib "$p/"*/*.dylib "$f/"*.framework/Versions/A/Qt*; do
    if LC_ALL=C grep -aFq -e "$HOME/" -e "$BASE/" -e "$APP/" "$bin"; then
        echo "Build path in $(basename "$bin")" >&2
        exit 1
    fi
    [[ $(lipo -archs "$bin") == "$ARCH" ]] || { echo "Unexpected architecture: $bin" >&2; exit 1; }
    otool -l "$bin" | awk -v target="$MACOSX_DEPLOYMENT_TARGET" '
        $1 == "minos" { ok = $2 + 0 <= target + 0 }
        END { exit !ok }
    ' || { echo "Incompatible with macOS $MACOSX_DEPLOYMENT_TARGET: $bin" >&2; exit 1; }
    while IFS= read -r path; do
        case "$path" in
            /usr/lib/*|/System/Library/*) ;;
            @rpath/*) test -f "$f/${path#@rpath/}" || { echo "Missing $path"; exit 1; } ;;
            *) echo "External dependency: $path"; exit 1 ;;
        esac
    done < <(otool -L "$bin" | sed -n '2,$s/^[[:space:]]*\(.*\) (compatibility version .*$/\1/p')
done
env -i HOME="$HOME" PATH=/usr/bin:/bin:/usr/sbin:/sbin "$exe" --lang en --check | grep '^encryption: openssl, OpenSSL 3\.'
env -i HOME="$HOME" PATH=/usr/bin:/bin:/usr/sbin:/sbin "$exe" --idioma es --comprobar | grep '^cifrado: openssl, OpenSSL 3\.'
cp -X "$APP/macos/README.txt" "$tmp/image/README.txt"
# The notes name the chip this image is for.
[[ $ARCH == arm64 ]] || sed -i '' 's/Apple Silicon/Intel/g' "$tmp/image/README.txt"
ln -s /Applications "$tmp/image/Applications"
if [[ -n $(find "$tmp/image" \( -name '.*' -o -name '__MACOSX' \) -print -quit) ]]; then
    echo "Unexpected metadata in disk image." >&2
    exit 1
fi
hdiutil create -quiet -volname Pontella -srcfolder "$tmp/image" -format UDZO -fs HFS+ "$tmp/$dmg"
hdiutil verify -quiet "$tmp/$dmg"
(cd "$tmp" && shasum -a 256 "$dmg" > "$dmg.sha256")
mv "$app" "$tmp/$dmg" "$tmp/$dmg.sha256" "$out/"
# Mark the portable bundle before signing. Its data lives outside the sealed app.
mkdir "$tmp/Pontella"
portable="$tmp/Pontella/Pontella.app"
ditto "$out/Pontella.app" "$portable"
touch "$portable/Contents/Resources/PontellaPortable"
codesign --force --sign - "$portable"
codesign --verify --deep --strict "$portable"
cat > "$tmp/Pontella/README.txt" <<'NOTE'
Move the entire extracted folder to a private, writable location before opening Pontella.
Keep Data private. It contains your identity, paired computers and temporary clipboard files.
macOS screen recording and accessibility permissions apply on each Mac.

Mueve toda la carpeta extraída a una ubicación privada con permisos de escritura antes de abrir Pontella.
No compartas Data. Contiene tu identidad, equipos y archivos temporales del portapapeles.
Autoriza la grabación de pantalla y la accesibilidad en cada Mac.
NOTE
ditto -c -k --keepParent "$tmp/Pontella" "$out/$zip"
(cd "$out" && shasum -a 256 "$zip" > "$zip.sha256")
echo "$out/Pontella.app"
echo "$out/$dmg"
echo "$out/$dmg.sha256"
