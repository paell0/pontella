# Build tools, downloads and dependencies live outside the repository.
APP=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
# The build is native: arm64 on Apple Silicon, x86_64 on Intel.
ARCH=$(uname -m)
if [[ $(uname -s) != Darwin || ($ARCH != arm64 && $ARCH != x86_64) ]]; then
    echo "Build these binaries on an Apple Silicon or Intel Mac." >&2
    exit 1
fi
BASE=${PONTELLA_CACHE:-"$HOME/Library/Caches/pontella-build"}
if [[ "$BASE" != /* || "$BASE" == / ]]; then
    echo "PONTELLA_CACHE must be an absolute path to a working directory." >&2
    exit 1
fi
QT="$BASE/qt/6.11.3/macos"
PREFIX=/opt/pontella
DEPS="$BASE/sdk$PREFIX"
BUILD="$BASE/build-macos"
JOBS=${JOBS:-4}
export PATH="$BASE/tools/bin:$DEPS/bin:$PATH"
export MACOSX_DEPLOYMENT_TARGET=14.0
export PKG_CONFIG_PATH="$DEPS/lib/pkgconfig"
export PKG_CONFIG_ALLOW_SYSTEM_CFLAGS=1 PKG_CONFIG_ALLOW_SYSTEM_LIBS=1
