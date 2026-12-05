#!/bin/bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
# 在容器里出 AppImage：build.sh <build-gen 目录> [<输出目录>]
#   <build-gen 目录> = vortex_android.py --target linux 写的 <输出>/linux/build-gen；输出缺省 ./dist
#   第一次会建镜像（下载约 400 MB），之后直接用。产物：<输出目录>/vortex-inferno-<代号>-aarch64.AppImage
# Build the AppImage in the container: build.sh <build-gen dir> [<output dir>]
#   <build-gen dir> = <output>/linux/build-gen written by vortex_android.py --target linux; output defaults to ./dist
#   The first run builds the image (~400 MB download), later runs reuse it. Output: <output dir>/vortex-inferno-<code>-aarch64.AppImage
set -euo pipefail
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd); REPO=$(cd "$HERE/../../.." && pwd)
GEN=$(cd "${1:?usage: build.sh <build-gen dir> [<output dir>]}" && pwd); OUT=${2:-$PWD/dist}; mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd)
docker build -t vortex-inferno-linux-build:1 "$HERE/.."
docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp \
  -v "$REPO:/src:ro" -v "$GEN:/gen:ro" -v "$OUT:/work" \
  vortex-inferno-linux-build:1 \
  bash /src/dm/linux/tools/build_appimage.sh --gen /gen --sysroot /opt/sysroot --out /work
