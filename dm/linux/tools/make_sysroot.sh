#!/bin/bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
# 交叉编译用的 ARM64 sysroot：从 deb.debian.org 下 Debian 12（bookworm，glibc 2.36）的 arm64 开发包，解开到 <目录>。
# 不装进系统、不要 root 以外的权限，也不要 binfmt / qemu；只要 apt-get 与 dpkg-deb（Debian / Ubuntu 主机或 dm/linux/docker 的容器里都有）。
# 选 bookworm 是为了旧 glibc：编出来的程序在 glibc ≥ 2.36 的发行版上都能跑（Fedora 37+、Debian 12+、Ubuntu 23.04+、ArmadaOS）。
# 用法：make_sysroot.sh <目录>
# ARM64 sysroot for cross-compiling: downloads Debian 12 (bookworm, glibc 2.36) arm64 development packages from deb.debian.org and unpacks them into <dir>.
# Nothing is installed into the system, and no binfmt / qemu is needed; only apt-get and dpkg-deb (present on Debian / Ubuntu hosts and in the dm/linux/docker container).
# bookworm is chosen for its older glibc: the result runs on any distribution with glibc >= 2.36 (Fedora 37+, Debian 12+, Ubuntu 23.04+, ArmadaOS).
# Usage: make_sysroot.sh <dir>
set -euo pipefail
OUT=$(mkdir -p "${1:?usage: make_sysroot.sh <dir>}" && cd "$1" && pwd)
W=$OUT.apt; rm -rf "$W"; mkdir -p "$W"/{state/lists/partial,cache/archives/partial,etc,debs}
echo "deb [arch=arm64 trusted=yes] http://deb.debian.org/debian bookworm main" > "$W/etc/sources.list"
O=(-o Dir::State="$W/state" -o Dir::Cache="$W/cache" -o Dir::Etc::SourceList="$W/etc/sources.list" -o Dir::Etc::SourceParts=/dev/null
   -o APT::Architectures::=arm64 -o Debug::NoLocking=1 -o APT::Sandbox::User=root)
apt-get "${O[@]}" update -q
PK="libsdl2-dev:arm64 libvulkan-dev:arm64 libc6-dev:arm64 libstdc++-12-dev:arm64 libgcc-12-dev:arm64 linux-libc-dev:arm64"
apt-cache "${O[@]}" depends --recurse --no-recommends --no-suggests --no-conflicts --no-breaks --no-replaces --no-enhances $PK 2>/dev/null \
  | grep -E '^[a-z0-9]' | grep ':arm64$' | grep -v -E '^(debconf|perl|python|dpkg|libc-bin|init-system|systemd|udev:)' | sort -u > "$W/pkgs.txt"
(cd "$W/debs" && apt-get "${O[@]}" download $(cat "$W/pkgs.txt"))
for d in "$W"/debs/*.deb; do dpkg-deb -x "$d" "$OUT"; done
# 绝对路径的符号链接改成相对的，才能在 sysroot 里解析 | turn absolute symlinks into relative ones so they resolve inside the sysroot
(cd "$OUT" && find . -type l -lname '/*' | while read -r l; do t=$(readlink "$l"); ln -sfn "$(realpath -m --relative-to="$(dirname "$l")" ".$t")" "$l"; done)
rm -rf "$W"
echo "sysroot: $OUT ($(du -sh "$OUT" | cut -f1))"
