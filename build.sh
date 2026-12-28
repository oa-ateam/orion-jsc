#!/bin/bash
# Builds out/libjsc.so. See README.md.
#   ANDROID_HOME    the Android SDK, with an NDK and CMake 3.22 or later
#   WEBKIT_ARCHIVE  optional: the WebKit archive, when it is already here (493 MB)
#   WEBKIT_LIBS     optional: a folder with the libraries of your own build of WebKit
set -euo pipefail
cd "$(dirname "$0")"; HERE="$PWD"
REVISION=defbcd8b8ddbc3706eee8e9dc21931e977ce09b9
SHA256=9d0f2d265eac3f298889e97ebf46dbca82078185b52ac91c0b98275764695dc4
SDK="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-$HOME/Library/Android/sdk}}"
NDK="${ANDROID_NDK_HOME:-$(ls -d "$SDK"/ndk/* 2>/dev/null | sort -V | tail -1)}"
[ -f "$NDK/build/cmake/android.toolchain.cmake" ] || { echo "The Android NDK is needed (looked in $SDK/ndk)" >&2; exit 1; }
CMAKE="$(ls "$SDK"/cmake/*/bin/cmake 2>/dev/null | sort -V | tail -1)"; CMAKE="${CMAKE:-cmake}"
NINJA="$(dirname "$CMAKE")/ninja"; [ -x "$NINJA" ] || NINJA=ninja
sha() { if command -v sha256sum >/dev/null; then sha256sum "$1"; else shasum -a 256 "$1"; fi | cut -d' ' -f1; }
if [ -z "${WEBKIT_LIBS:-}" ]; then
  WEBKIT_LIBS="$HERE/webkit/bun-webkit/lib"
  if [ ! -f "$HERE/webkit/.ok" ]; then
    mkdir -p webkit; FILE="${WEBKIT_ARCHIVE:-$HERE/webkit/archive.tar.gz}"
    [ -n "${WEBKIT_ARCHIVE:-}" ] || curl -fL -o "$FILE" "https://github.com/oven-sh/WebKit/releases/download/autobuild-$REVISION/bun-webkit-linux-arm64-android.tar.gz"
    [ "$(sha "$FILE")" = "$SHA256" ] || { echo "The WebKit archive is not the expected one" >&2; exit 1; }
    tar -xzf "$FILE" -C webkit bun-webkit/lib; touch webkit/.ok
  fi
fi
"$CMAKE" -S . -B out/cmake -G Ninja -DCMAKE_MAKE_PROGRAM="$NINJA" -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-26 -DANDROID_STL=c++_shared -DCMAKE_BUILD_TYPE=RelWithDebInfo -DORION_JSC="$(cd "$WEBKIT_LIBS" && pwd)"
"$CMAKE" --build out/cmake
"$(ls "$NDK"/toolchains/llvm/prebuilt/*/bin/llvm-strip | tail -1)" --strip-unneeded -o out/libjsc.so out/cmake/libjsc.so
echo "$HERE/out/libjsc.so"
