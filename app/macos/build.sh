#!/bin/bash
set -euo pipefail
source "$(dirname "$0")/env.sh"
if [[ ! -x "$BASE/tools/bin/cmake" || ! -x "$DEPS/bin/pkgconf" ]]; then
    echo "Run macos/setup.sh before building." >&2
    exit 1
fi
# Some Command Line Tools installations have an empty c++/v1 ahead of the SDK.
flags=""
if ! clang++ -std=c++20 -x c++ -fsyntax-only - <<< '#include <atomic>' 2>/dev/null; then
    flags="-isystem \"$(xcrun --show-sdk-path)/usr/include/c++/v1\""
fi
cmake --fresh -G Ninja -S "$APP" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DPONTELLA_TESTS=ON \
    -DCMAKE_OSX_ARCHITECTURES="$ARCH" -DCMAKE_OSX_DEPLOYMENT_TARGET="$MACOSX_DEPLOYMENT_TARGET" \
    -DCMAKE_PREFIX_PATH="$QT;$DEPS" -DOPENSSL_ROOT_DIR="$DEPS" -DPKG_CONFIG_EXECUTABLE="$DEPS/bin/pkgconf" \
    -DCMAKE_CXX_FLAGS="$flags" -DCMAKE_OBJCXX_FLAGS="$flags"
cmake --build "$BUILD" --parallel "$JOBS"
if [[ ${PONTELLA_TEST_JOBS:-1} -gt 1 ]]; then
    bash "$APP/tests/run_all.sh" "$BUILD/tests" "$PONTELLA_TEST_JOBS"
    ctest --test-dir "$BUILD" -R '^macos$' --output-on-failure
else
    ctest --test-dir "$BUILD" --output-on-failure
fi
