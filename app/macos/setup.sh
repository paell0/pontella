#!/bin/bash
# Development dependencies for this Mac's chip. No sudo or Homebrew required.
set -euo pipefail
source "$(dirname "$0")/env.sh"
mkdir -p "$BASE"
cd "$BASE"
if [[ ! -x tools/bin/aqt || ! -x tools/bin/cmake || ! -x tools/bin/ninja ]]; then
    "${PYTHON:-python3}" -m venv tools
    tools/bin/python -m pip install 'aqtinstall==3.3.0' 'cmake==3.31.10' 'ninja==1.13.2'
fi
if [[ ! -x "$QT/bin/lrelease" || ! -d "$QT/lib/QtQml.framework" || ! -d "$QT/lib/QtWidgets.framework" ]]; then
    aqt install-qt mac desktop 6.11.3 clang_64 --archives qtbase qttools qttranslations qtdeclarative -O qt
fi

# Stage libraries in the cache. Paths compiled into the libraries stay the same on every Mac.
mkdir -p "$BASE/sdk/build"
cd "$BASE/sdk/build"
fetch_source() {
    local archive="$BASE/$1" url=$2 sha=$3 dir=$4
    if [[ ! -f $archive ]]; then
        curl -fLSs --retry 2 -o "$archive.part" "$url"
        mv "$archive.part" "$archive"
    fi
    echo "$sha  $archive" | shasum -a 256 -c -
    if [[ ! -d $dir ]]; then tar xf "$archive"; fi
}

if [[ ! -x "$DEPS/bin/pkgconf" ]]; then
    fetch_source pkgconf-3.0.11.tar.xz https://distfiles.ariadne.space/pkgconf/pkgconf-3.0.11.tar.xz \
        d0cd841bc8e55b9da888106c00dc256d05b7d1d8e5a46f4be4eb4c5125bd2dc4 pkgconf-3.0.11
    (
        cd pkgconf-3.0.11
        ./configure --prefix="$DEPS" --disable-shared --enable-static
        make -j"$JOBS" install
    )
fi
if [[ ! -f "$DEPS/include/openssl/ssl.h" || ! -f "$DEPS/lib/libssl.3.dylib" ]]; then
    fetch_source openssl-3.5.10.tar.gz https://github.com/openssl/openssl/releases/download/openssl-3.5.10/openssl-3.5.10.tar.gz \
        809c73022dfbda5dc7c6c6908cb838d59cbbace61c02f4e6b5cbf0b3c456ca03 openssl-3.5.10
    (
        cd openssl-3.5.10
        ./Configure "darwin64-$ARCH-cc" shared no-tests no-docs no-autoload-config --prefix="$PREFIX" --libdir=lib
        make -j"$JOBS" build_libs
        make DESTDIR="$BASE/sdk" install_dev
        cd "$DEPS/lib"
        install_name_tool -change "$PREFIX/lib/libcrypto.3.dylib" @rpath/libcrypto.3.dylib libssl.3.dylib
        for lib in libcrypto.3.dylib libssl.3.dylib; do
            install_name_tool -id "@rpath/$lib" "$lib"
            codesign --force --sign - "$lib"
        done
    )
fi
# x264 and FFmpeg assemble their Intel code with nasm, which Xcode doesn't include.
if [[ $ARCH == x86_64 && ! -x "$DEPS/bin/nasm" ]]; then
    fetch_source nasm-2.16.03.tar.xz https://www.nasm.us/pub/nasm/releasebuilds/2.16.03/nasm-2.16.03.tar.xz \
        1412a1c760bbd05db026b6c0d1657affd6631cd0a63cddb6f73cc6d4aa616148 nasm-2.16.03
    (
        cd nasm-2.16.03
        ./configure --prefix="$DEPS"
        make -j"$JOBS"
        make install
    )
fi
if [[ ! -f "$DEPS/lib/libx264.a" ]]; then
    rev=b35605ace3ddf7c1a5d67a2eb553f034aef41d55
    fetch_source x264.tar.gz "https://codeload.github.com/mirror/x264/tar.gz/$rev" \
        cd71a7515b0e9a012e1ac9b1f8415bebcaf6fc97d4db32286642ac4c0fbe24f9 "x264-$rev"
    (
        cd "x264-$rev"
        ./configure --prefix="$DEPS" --enable-static --disable-cli --enable-pic --bit-depth=8 --chroma-format=420
        make -j"$JOBS" install
    )
fi
if [[ ! -f "$DEPS/lib/libavcodec.62.dylib" || ! -f "$DEPS/lib/libswscale.9.dylib" ]]; then
    fetch_source ffmpeg-8.1.4.tar.xz https://ffmpeg.org/releases/ffmpeg-8.1.4.tar.xz \
        8155bdaf6640bfcec206d543a152832d1737a225eb64edf7d9e4f912f0f04bac ffmpeg-8.1.4
    (
        cd ffmpeg-8.1.4
        ./configure --prefix="$PREFIX" --pkg-config=pkgconf --cc=clang --arch="$ARCH" \
            --disable-everything --disable-autodetect --disable-static --enable-shared --install-name-dir=@rpath \
            --disable-programs --disable-doc --disable-network --disable-avformat --disable-avdevice \
            --disable-avfilter --disable-swresample --enable-swscale --enable-videotoolbox \
            --enable-hwaccel=h264_videotoolbox --enable-decoder=h264 --enable-parser=h264 \
            --enable-gpl --enable-version3 --enable-libx264 --enable-encoder=libx264 \
            --extra-cflags=-mmacosx-version-min=14.0 --extra-ldflags=-mmacosx-version-min=14.0
        make -j"$JOBS" DESTDIR="$BASE/sdk" install
    )
fi
# FFmpeg writes absolute include and library paths even when prefix is relative.
sed -i '' -e 's|^prefix=/opt/pontella$|prefix=${pcfiledir}/../..|' \
          -e 's|^libdir=/opt/pontella/lib$|libdir=${prefix}/lib|' \
          -e 's|^includedir=/opt/pontella/include$|includedir=${prefix}/include|' \
          "$DEPS"/lib/pkgconfig/*.pc
for lib in libavcodec libswscale libavutil libssl libcrypto; do
    test -d "$(pkgconf --variable=includedir "$lib")"
    test -f "$(pkgconf --variable=libdir "$lib")/$lib.dylib"
done
pkgconf --modversion libavcodec libswscale libavutil openssl
