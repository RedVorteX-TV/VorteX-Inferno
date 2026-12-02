# 在 x86_64 上交叉编译 ARM64 Linux（clang + lld + Debian arm64 sysroot）：-DDM_SYSROOT=<sysroot>
# Cross-compile ARM64 Linux on x86_64 (clang + lld + a Debian arm64 sysroot): -DDM_SYSROOT=<sysroot>
# 在 ARM64 机器上直接构建不需要这个文件。 | Not needed when building natively on an ARM64 machine.
set(CMAKE_SYSTEM_NAME Linux)
set(CMAKE_SYSTEM_PROCESSOR aarch64)
if(NOT DM_SYSROOT)
  set(DM_SYSROOT $ENV{DM_SYSROOT})
endif()
set(CMAKE_SYSROOT ${DM_SYSROOT})
set(triple aarch64-linux-gnu)
set(CMAKE_C_COMPILER clang)
set(CMAKE_CXX_COMPILER clang++)
set(CMAKE_ASM_COMPILER clang)
set(CMAKE_C_COMPILER_TARGET ${triple})
set(CMAKE_CXX_COMPILER_TARGET ${triple})
set(CMAKE_ASM_COMPILER_TARGET ${triple})
set(CMAKE_EXE_LINKER_FLAGS_INIT "-fuse-ld=lld")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "-fuse-ld=lld")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)
# pkg-config 用 sysroot 里的 .pc：调用 cmake 前导出 PKG_CONFIG_SYSROOT_DIR=<sysroot> 与
# PKG_CONFIG_LIBDIR=<sysroot>/usr/lib/aarch64-linux-gnu/pkgconfig:<sysroot>/usr/share/pkgconfig（build_appimage.sh 会做）
# pkg-config must read the sysroot's .pc files: export PKG_CONFIG_SYSROOT_DIR=<sysroot> and
# PKG_CONFIG_LIBDIR=<sysroot>/usr/lib/aarch64-linux-gnu/pkgconfig:<sysroot>/usr/share/pkgconfig before running cmake (build_appimage.sh does)
