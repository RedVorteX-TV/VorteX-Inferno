#!/bin/bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
# libdm.so, libpackbuild.so, libdeswizzle.so y libdmsh_shaders.so (arm64-v8a) con el NDK, como haría Gradle | native libraries, as Gradle would
set -e
: "${ANDROID_HOME:?}" "${KIT:?}"
SRC=$(cd "$(dirname "$0")/../../../.." && pwd); NDK=$ANDROID_HOME/ndk/29.0.14206865; CM=$ANDROID_HOME/cmake/3.31.6/bin
B=${OUT:-$KIT/out}/native; mkdir -p "$B"
"$CM/cmake" -S "$SRC/dm/android" -B "$B" -G Ninja -DCMAKE_MAKE_PROGRAM="$CM/ninja" -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-31 -DANDROID_STL=c++_static -DCMAKE_BUILD_TYPE=RelWithDebInfo -DDM_GEN_DIR="$KIT/build-gen" \
  -DPython3_EXECUTABLE="$(command -v python3)" > "$B/configure.log" 2>&1 || { tail -20 "$B/configure.log"; exit 1; }
"$CM/ninja" -C "$B" dm packbuild deswizzle dmsh_shaders hook_impl main_hook file_redirect_hook gsl_alloc_hook > "$B/build.log" 2>&1 || { grep -E 'error|undefined' "$B/build.log" | head -30; exit 1; }
ls -la "$B"/*.so
