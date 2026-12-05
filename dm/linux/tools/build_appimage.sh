#!/bin/bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
# 出 Linux ARM64 的 AppImage（不含任何游戏内容）：玩家用自己的游戏文件做导入包（dm/tools/vortex_android.py --target linux），AppImage 运行时读它。
#   build_appimage.sh --gen <输出目录>/linux/build-gen [--out <目录>] [--sysroot <目录>] [--runtime <runtime-aarch64>] [--appdir-only] [--jobs N]
#   --gen       vortex_android.py --target linux 写出的 build-gen/（三份替身表 + 亮度表 + PRODUCT）；替身只有表的条数，内容在导入包的 derived.tsv
#   --sysroot   x86_64 上交叉编译用的 ARM64 sysroot；缺省 $DM_ROOT/build/cache/linux-sysroot，没有就用 make_sysroot.sh 现做（约 90 MB 下载）
#   --runtime   AppImage 的 aarch64 运行时（type2-runtime 的 runtime-aarch64）；缺省从 GitHub 下载到缓存
#   --appdir-only  只出 AppDir（与 .tar.gz），不打 AppImage
#   --runsh     把这份 run.sh 放进 AppImage（usr/share/vortex-inferno/run.sh）：启动器的「Preparar juego」用它从玩家的 .nsp 做导入包
# 在 ARM64 机器上直接编（要 clang 或 gcc、cmake、pkg-config、python3、SDL2 与 Vulkan 的开发包）；在 x86_64 上用 clang + lld 交叉编译（Debian / Ubuntu 主机，
# 或任何有 Docker 的机器：dm/linux/docker/build.sh）。产物：<out>/vortex-inferno-<代号>-aarch64.AppImage。
# Build the Linux ARM64 AppImage (no game content): players make the import pack from their own game files (dm/tools/vortex_android.py --target linux) and the
# AppImage reads it at run time.
#   build_appimage.sh --gen <output dir>/linux/build-gen [--out <dir>] [--sysroot <dir>] [--runtime <runtime-aarch64>] [--appdir-only] [--jobs N]
#   --gen       the build-gen/ written by vortex_android.py --target linux (three stand-in tables + the brightness table + PRODUCT); the stand-ins only carry
#               table sizes, the content is in the import pack's derived.tsv
#   --sysroot   ARM64 sysroot for cross-compiling on x86_64; default $DM_ROOT/build/cache/linux-sysroot, made with make_sysroot.sh when missing (~90 MB download)
#   --runtime   the AppImage aarch64 runtime (type2-runtime's runtime-aarch64); downloaded from GitHub into the cache by default
#   --appdir-only  produce only the AppDir (and a .tar.gz), no AppImage
#   --runsh     put this run.sh in the AppImage (usr/share/vortex-inferno/run.sh): the launcher's "Preparar juego" uses it to make the pack from the player's .nsp
# Builds natively on ARM64 (needs clang or gcc, cmake, pkg-config, python3, SDL2 and Vulkan development packages) or cross-compiles with clang + lld on x86_64
# (Debian / Ubuntu hosts, or any machine with Docker: dm/linux/docker/build.sh). Output: <out>/vortex-inferno-<code>-aarch64.AppImage.
set -euo pipefail
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd); LX=$(cd "$HERE/.." && pwd); DM=$(cd "$LX/.." && pwd)
ROOT=${DM_ROOT:-$HOME/dm-work}
GEN= OUT=$ROOT/build/linux_appimage SYSROOT= RUNTIME= RUNSH= APPDIR_ONLY=0 JOBS=$(nproc 2>/dev/null || echo 4)
while [ $# -gt 0 ]; do case "$1" in
  --gen) GEN=$2; shift 2;; --out) OUT=$2; shift 2;; --sysroot) SYSROOT=$2; shift 2;; --runtime) RUNTIME=$2; shift 2;;
  --appdir-only) APPDIR_ONLY=1; shift;; --jobs) JOBS=$2; shift 2;; --runsh) RUNSH=$2; shift 2;;
  -h|--help) sed -n '2,12p' "$0"; exit 0;; *) echo "argumento desconocido / unknown argument: $1" >&2; exit 2;; esac; done
t() { echo "[$(date +%T)] $*"; }; die() { t "ERROR: $*"; exit 1; }
[ -n "$GEN" ] || die "falta --gen <salida>/linux/build-gen (vortex_android.py --target linux) / missing --gen"
GEN=$(cd "$GEN" && pwd)
for f in dm_vault_tab.h dm_hud_exp.h dm_touch_native_art.c dm_bright_levels.inc; do [ -f "$GEN/$f" ] || die "falta $GEN/$f"; done
# 只编替身：真表编进去的包里就带了游戏内容 | stand-ins only: a package with the real tables compiled in would carry game content
for f in dm_vault_tab.h dm_hud_exp.h dm_touch_native_art.c; do grep -q 'dm_derived_rt.h' "$GEN/$f" || die "$GEN/$f no es un sustituto (stand-in): regenera con vortex_android.py --target linux"; done
P=$(head -1 "$DM/PRODUCT" | tr -d '[:space:]')
if [ -f "$GEN/PRODUCT" ]; then G=$(head -1 "$GEN/PRODUCT" | tr -d '[:space:]'); [ "$G" = "$P" ] || die "build-gen es de $G pero el código es $P: regenera el paquete con esta versión / pack is for $G, source is $P"; fi
# 工作树里平时构建留下的真表会先于 build-gen 被 #include "…" 找到 | real tables left in the working tree by other builds would be found before build-gen by #include "..."
# （ios/Sources/dm_touch_native_art.c 不查：CMake 只编 DM_GEN_DIR 里那份，源码树里的不进构建 | not checked: CMake only compiles the copy in DM_GEN_DIR)
for f in host/dm_vault_tab.h host/dm_hud_exp.h host/dm_bright_levels.inc; do
  [ ! -e "$DM/$f" ] || die "hay una tabla generada en el árbol de código: $DM/$f (muévela antes de construir) / generated table in the source tree"; done
mkdir -p "$OUT"; OUT=$(cd "$OUT" && pwd); B=$OUT/build; A=$OUT/AppDir; CACHE=$ROOT/build/cache; mkdir -p "$CACHE"
ARCH=$(uname -m)
CM=(-S "$LX" -B "$B" -DCMAKE_BUILD_TYPE=Release -DDM_GEN_DIR="$GEN")
if [ "$ARCH" = aarch64 ] || [ "$ARCH" = arm64 ]; then
  t "compilación nativa ARM64 / native ARM64 build"
  # 只能用 clang（同安卓 NDK）：代码里有苹果式段名（"__DATA,swhle"），gcc 的汇编器不认；链接用 lld
  # clang only (as the Android NDK): the code uses Apple-style section names ("__DATA,swhle") that gcc's assembler rejects; link with lld
  command -v clang >/dev/null && command -v clang++ >/dev/null || die "hace falta clang (dnf install clang lld / apt install clang lld)"
  CM+=(-DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_ASM_COMPILER=clang)
  command -v ld.lld >/dev/null && CM+=(-DCMAKE_EXE_LINKER_FLAGS=-fuse-ld=lld -DCMAKE_SHARED_LINKER_FLAGS=-fuse-ld=lld)
  # 以前用别的编译器配置过的构建目录要清掉 | a build dir configured earlier with another compiler must be cleared
  grep -q 'CMAKE_C_COMPILER:.*clang' "$B/CMakeCache.txt" 2>/dev/null || rm -rf "$B"
  STRIP=$(command -v llvm-strip || command -v strip)
  LIBDIRS="/usr/lib64 /usr/lib/aarch64-linux-gnu /usr/lib /lib64"
else
  t "compilación cruzada $ARCH → aarch64 (clang + lld) / cross build"
  for c in clang clang++ ld.lld cmake pkg-config python3; do command -v $c >/dev/null || die "falta $c (apt install clang lld cmake pkg-config python3)"; done
  [ -n "$SYSROOT" ] || SYSROOT=$CACHE/linux-sysroot
  [ -f "$SYSROOT/usr/include/SDL2/SDL.h" ] || { t "creando sysroot ARM64 / making the ARM64 sysroot: $SYSROOT"; "$HERE/make_sysroot.sh" "$SYSROOT"; }
  SYSROOT=$(cd "$SYSROOT" && pwd)
  export PKG_CONFIG_SYSROOT_DIR=$SYSROOT PKG_CONFIG_LIBDIR=$SYSROOT/usr/lib/aarch64-linux-gnu/pkgconfig:$SYSROOT/usr/share/pkgconfig PKG_CONFIG_PATH=
  CM+=(-DCMAKE_TOOLCHAIN_FILE="$LX/cmake/aarch64-linux-clang.cmake" -DDM_SYSROOT="$SYSROOT")
  STRIP=$(command -v llvm-strip || ls /usr/bin/llvm-strip-* 2>/dev/null | sort -V | tail -1)
  LIBDIRS="$SYSROOT/usr/lib/aarch64-linux-gnu $SYSROOT/lib/aarch64-linux-gnu"
fi
t "cmake"; cmake "${CM[@]}" > "$OUT/cmake.log" 2>&1 || { tail -20 "$OUT/cmake.log"; die "cmake falló / failed: $OUT/cmake.log"; }
t "compilando / building (-j$JOBS)"; cmake --build "$B" -j"$JOBS" > "$OUT/build.log" 2>&1 || { grep -E "error|Error" "$OUT/build.log" | head -20; die "compilación falló / build failed: $OUT/build.log"; }
file "$B/vortex-inferno" 2>/dev/null | grep -q 'aarch64' || die "el ejecutable no es aarch64 / not an aarch64 executable"

t "AppDir"
rm -rf "$A"; mkdir -p "$A/usr/bin" "$A/usr/lib/fallback" "$A/usr/share/applications" "$A/usr/share/icons/hicolor/256x256/apps"
cp "$B/vortex-inferno" "$A/usr/bin/"
# 去掉调试信息、留符号表（崩溃回溯里 dladdr 认函数名）| drop debug info, keep the symbol table (dladdr names functions in crash backtraces)
[ -n "${STRIP:-}" ] && "$STRIP" --strip-debug "$A/usr/bin/vortex-inferno" || t "sin strip / no strip tool, keeping debug info"
cp "$LX/appimage/AppRun" "$A/AppRun"; chmod +x "$A/AppRun"
cp "$LX/appimage/vortex-inferno.desktop" "$A/vortex-inferno.desktop"; cp "$LX/appimage/vortex-inferno.desktop" "$A/usr/share/applications/"
ICON=$DM/branding/vortex-inferno-1024.png
python3 - "$ICON" "$A/vortex-inferno.png" <<'PY' 2>/dev/null || cp "$ICON" "$A/vortex-inferno.png"
import sys; from PIL import Image; Image.open(sys.argv[1]).convert('RGBA').resize((256, 256), Image.LANCZOS).save(sys.argv[2])
PY
cp "$A/vortex-inferno.png" "$A/usr/share/icons/hicolor/256x256/apps/"; ln -sf vortex-inferno.png "$A/.DirIcon"
# 备用库：系统没有 SDL2 时 AppRun 才用（libSDL2 + 它直接依赖、又不是每个发行版都有的几个）| fallback libraries, used by AppRun only when the system lacks SDL2
# Fedora 的 libSDL2 是 sdl2-compat（底下是 SDL3），所以 libSDL3 也带上 | Fedora's libSDL2 is sdl2-compat (SDL3 underneath), so libSDL3 comes along too
for lib in libSDL2-2.0.so.0 libSDL3.so.0 libsamplerate.so.0 libdecor-0.so.0 libXss.so.1; do
  src=; for d in $LIBDIRS; do [ -e "$d/$lib" ] && { src=$d/$lib; break; }; done
  if [ -n "$src" ]; then cp -L "$src" "$A/usr/lib/fallback/$lib"; else t "(respaldo opcional no encontrado / optional fallback not found: $lib)"; fi
done
# 许可证 | licenses
mkdir -p "$A/usr/share/doc/vortex-inferno"; cp "$DM/../LICENSE" "$A/usr/share/doc/vortex-inferno/LICENSE"
[ -f "$DM/../docs/DEPENDENCIES.md" ] && cp "$DM/../docs/DEPENDENCIES.md" "$A/usr/share/doc/vortex-inferno/"
# migración de nombres viejos (la ejecuta AppRun) | old-name migration (run by AppRun)
mkdir -p "$A/usr/share/vortex-inferno"; cp "$LX/tools/migrar_nombre.sh" "$A/usr/share/vortex-inferno/migrar_nombre.sh"
if [ -n "$RUNSH" ]; then   # preparador integrado (lleva dentro el código fuente; no contiene nada del juego) | built-in preparer (carries the source; no game content)
  [ -f "$RUNSH" ] && grep -aq '^__PAYLOAD_BELOW__$' "$RUNSH" || die "--runsh: $RUNSH no es un run.sh con código / not a run.sh with a payload"
  mkdir -p "$A/usr/share/vortex-inferno"; cp "$RUNSH" "$A/usr/share/vortex-inferno/run.sh"; chmod +x "$A/usr/share/vortex-inferno/run.sh"
  # copia en la ruta vieja para que los lanzadores de la 1.1.0 y anteriores, al actualizar, encuentren el instalador (mksquashfs la guarda
  # una sola vez: no ocupa más). Quitar dentro de una o dos versiones | copy at the old path for 1.1.0-and-older launchers updating to this
  mkdir -p "$A/usr/share/d2r-mobile"; cp "$RUNSH" "$A/usr/share/d2r-mobile/run.sh"; chmod +x "$A/usr/share/d2r-mobile/run.sh"
  t "run.sh incluido / bundled ($(du -h "$RUNSH" | cut -f1))"
fi
NAME=vortex-inferno-$P-aarch64
tar -C "$OUT" -czf "$OUT/$NAME.AppDir.tar.gz" AppDir
if [ $APPDIR_ONLY = 1 ]; then t "listo / done: $A ($OUT/$NAME.AppDir.tar.gz)"; exit 0; fi

command -v mksquashfs >/dev/null || die "falta mksquashfs (apt install squashfs-tools / dnf install squashfs-tools)"
if [ -z "$RUNTIME" ]; then
  RUNTIME=$CACHE/appimage-runtime-aarch64
  if [ ! -s "$RUNTIME" ]; then
    t "descargando el runtime de AppImage / downloading the AppImage runtime (aarch64)"
    curl -fL --retry 3 -o "$RUNTIME.part" https://github.com/AppImage/type2-runtime/releases/download/continuous/runtime-aarch64 && mv "$RUNTIME.part" "$RUNTIME" \
      || die "no pude descargar runtime-aarch64; bájalo a mano y pásalo con --runtime / download failed, pass --runtime"
  fi
fi
head -c 4 "$RUNTIME" | grep -q 'ELF' || die "$RUNTIME no es un ELF / not an ELF"
t "squashfs"
rm -f "$OUT/app.squashfs"
mksquashfs "$A" "$OUT/app.squashfs" -root-owned -noappend -comp zstd -Xcompression-level 19 -quiet > /dev/null 2>&1 \
  || mksquashfs "$A" "$OUT/app.squashfs" -root-owned -noappend -comp gzip -quiet > /dev/null
cat "$RUNTIME" "$OUT/app.squashfs" > "$OUT/$NAME.AppImage"; chmod +x "$OUT/$NAME.AppImage"; rm -f "$OUT/app.squashfs"
t "listo / done: $OUT/$NAME.AppImage ($(du -h "$OUT/$NAME.AppImage" | cut -f1))"
