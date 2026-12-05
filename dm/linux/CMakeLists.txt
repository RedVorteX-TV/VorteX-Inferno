# SPDX-License-Identifier: MIT
# Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
# Linux 宿主构建（ARM64，glibc，DM_LINUX）：同安卓 dm/android/CMakeLists.txt——源文件清单从 dm/host/Makefile 取，汇编经 asm_elf.py 转 ELF，
# 安卓的 compat/（苹果 libc 扩展的薄实现）在 glibc 上同样适用；平台层换成 SDL2（窗口、手柄、音频）+ Vulkan（呈现端由安卓的派生）。
# 必需：-DDM_GEN_DIR=<目录>，内含 dm_vault_tab.h / dm_hud_exp.h / dm_bright_levels.inc / dm_touch_native_art.c（壳：替身，见 dm/linux/tools/build_appimage.sh）。
# 产物：vortex-inferno（AppImage 里的可执行文件）。
#
# Linux host build (ARM64, glibc, DM_LINUX): like Android's dm/android/CMakeLists.txt -- the source list comes from dm/host/Makefile, assembly goes
# through asm_elf.py to ELF, and Android's compat/ (thin implementations of Apple libc extensions) applies to glibc as well; the platform layer is
# SDL2 (window, controllers, audio) + Vulkan (the presenter is derived from Android's).
# Required: -DDM_GEN_DIR=<directory> with dm_vault_tab.h / dm_hud_exp.h / dm_bright_levels.inc / dm_touch_native_art.c (shell: stand-ins, see
# dm/linux/tools/build_appimage.sh).
# Output: vortex-inferno (the executable inside the AppImage).
cmake_minimum_required(VERSION 3.22)
project(dm_linux C CXX ASM)
if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64|ARM64)$")
  message(FATAL_ERROR "Solo ARM64 / ARM64 only: the game code runs natively (CMAKE_SYSTEM_PROCESSOR=${CMAKE_SYSTEM_PROCESSOR})")
endif()
get_filename_component(DM_PATH_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../.. ABSOLUTE)
foreach(map "${CMAKE_BINARY_DIR}=build" "${DM_GEN_DIR}=gen" "${DM_PATH_ROOT}=src")
  add_compile_options("-ffile-prefix-map=${map}")
endforeach()
add_compile_definitions(DM_LINUX=1)

add_subdirectory(../third_party/spirv-tools ${CMAKE_CURRENT_BINARY_DIR}/spirv-tools)   # 先于引擎（gfx-inline） | before the engine (gfx-inline)
add_subdirectory(../gfx/vulkan ${CMAKE_CURRENT_BINARY_DIR}/vulkan)
target_compile_definitions(dm_vulkan_engine PRIVATE _GNU_SOURCE=1)   # glibc：pthread_setname_np 等（bionic 缺省就有）| glibc: pthread_setname_np and friends (bionic has them by default)

set(DM ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(HOST ${DM}/host)
foreach(f dm_vault_tab.h dm_hud_exp.h dm_bright_levels.inc dm_touch_native_art.c)
  if(NOT DM_GEN_DIR OR NOT EXISTS ${DM_GEN_DIR}/${f})
    message(FATAL_ERROR "Falta / missing -DDM_GEN_DIR=<dir> with ${f} (dm/linux/tools/build_appimage.sh makes it)")
  endif()
endforeach()
find_package(Python3 REQUIRED COMPONENTS Interpreter)
find_package(PkgConfig REQUIRED)
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2>=2.0.12)

file(STRINGS ${DM}/PRODUCT DM_PRODUCT_CODE LIMIT_COUNT 1)
string(STRIP "${DM_PRODUCT_CODE}" DM_PRODUCT_CODE)
# Versión del port Linux (dm/linux/PORT_VERSION): va en el programa para que run.sh reconozca una AppImage de su misma versión
# Linux port version (dm/linux/PORT_VERSION): embedded in the program so run.sh can recognise an AppImage of its own version
file(STRINGS ${CMAKE_CURRENT_SOURCE_DIR}/PORT_VERSION DM_LINUX_PORT_VERSION LIMIT_COUNT 1)
string(STRIP "${DM_LINUX_PORT_VERSION}" DM_LINUX_PORT_VERSION)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${DM}/PRODUCT)

# 覆盖层指纹（同安卓）| Overlay fingerprint (as Android)
set(DM_OVERLAY_TOOL ${DM}/ios/tools/overlay_contract.py)
get_filename_component(DM_REPO_ROOT ${DM}/.. ABSOLUTE)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${DM_OVERLAY_TOOL})
execute_process(COMMAND ${Python3_EXECUTABLE} ${DM_OVERLAY_TOOL} --inputs
  OUTPUT_VARIABLE overlay_inputs RESULT_VARIABLE overlay_result OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT overlay_result EQUAL 0)
  message(FATAL_ERROR "Cannot read overlay contract dependencies")
endif()
string(REPLACE "\r\n" "\n" overlay_inputs "${overlay_inputs}")
string(REPLACE "\n" ";" overlay_inputs "${overlay_inputs}")
list(TRANSFORM overlay_inputs PREPEND "${DM_REPO_ROOT}/")
set(DM_OVERLAY_HEADER ${CMAKE_CURRENT_BINARY_DIR}/dm_overlay_contract.h)
add_custom_command(OUTPUT ${DM_OVERLAY_HEADER}
  COMMAND ${Python3_EXECUTABLE} ${DM_OVERLAY_TOOL} --repo-root ${DM_REPO_ROOT} --header ${DM_OVERLAY_HEADER}
  DEPENDS ${overlay_inputs} VERBATIM)

# 源文件清单：与安卓同一个解析器 | Source list: the same parser as Android
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${HOST}/Makefile ${DM}/android/tools/host_sources.py)
execute_process(COMMAND ${Python3_EXECUTABLE} ${DM}/android/tools/host_sources.py
  ${HOST}/Makefile ${CMAKE_CURRENT_BINARY_DIR}/host_sources.cmake RESULT_VARIABLE parse_result)
if(NOT parse_result EQUAL 0)
  message(FATAL_ERROR "Cannot parse host sources")
endif()
include(${CMAKE_CURRENT_BINARY_DIR}/host_sources.cmake)
file(GLOB HLE_SRCS CONFIGURE_DEPENDS ${HOST}/hle_*.c)
file(GLOB GFX_SRCS CONFIGURE_DEPENDS ${DM}/gfx/*.c ${DM}/gfx/nvn/*.c ${DM}/gfx/tex/*.c)

# 汇编：Mach-O → ELF | Assembly: Mach-O → ELF
set(ASM_SRCS)
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/asm)
foreach(s ${HOST}/entry.S ${DM}/gfx/nvn/nvn_entry.S ${DM}/gfx/nvn/nvn_thunks.S)
  get_filename_component(n ${s} NAME)
  set(out ${CMAKE_CURRENT_BINARY_DIR}/asm/${n})
  add_custom_command(OUTPUT ${out} COMMAND ${Python3_EXECUTABLE} ${DM}/android/tools/asm_elf.py ${s} ${out}
                     DEPENDS ${s} ${DM}/android/tools/asm_elf.py VERBATIM)
  list(APPEND ASM_SRCS ${out})
endforeach()

set(LINUX_SRCS
  ${CMAKE_CURRENT_SOURCE_DIR}/front_linux.c
  ${CMAKE_CURRENT_SOURCE_DIR}/vulkan_present_linux.cpp
  ${DM}/android/compat/clonefile.c
  ${DM}/android/compat/digest.c
  ${DM}/android/compat/mach_thread.c
  ${DM}/android/compat/mach_symbols.c
  ${DM}/android/overlay_validate.c
  ${DM}/gfx/vulkan/nvn_vk.c
  ${DM}/ios/Sources/dm_touch_game_state.c
  ${DM}/ios/Sources/dm_touch_game_identity.c
  ${DM}/ios/Sources/dm_touch_game_bridge.c
  ${DM_GEN_DIR}/dm_touch_native_art.c)

list(REMOVE_DUPLICATES HOST_SRCS)
add_library(dmcore STATIC ${HOST_SRCS} ${HLE_SRCS} ${GFX_SRCS} ${LIBDEFLATE_SRCS} ${ASM_SRCS} ${LINUX_SRCS})
target_include_directories(dmcore PUBLIC ${HOST} ${DM}/gfx/nvn/include ${DM}/android/compat/include ${DM_GEN_DIR} ${DM}/ios/Sources ${CMAKE_CURRENT_SOURCE_DIR})
set(DM_CFLAGS -O1 -g -Wall -Wno-unused-function -fno-strict-aliasing -include ${DM}/android/compat/include/dm_android_compat.h)
target_compile_options(dmcore PUBLIC $<$<COMPILE_LANGUAGE:C>:${DM_CFLAGS} -std=gnu17>)
target_link_libraries(dmcore PUBLIC dm_vulkan_engine PkgConfig::SDL2 m dl pthread)

# 可执行文件：main.c 以 -Dmain=dm_main 编（同 iOS / 安卓 App），入口 main_linux.c
# Executable: main.c built with -Dmain=dm_main (as the iOS / Android App), entry main_linux.c
add_library(dm_app_main OBJECT ${HOST}/main.c)
target_link_libraries(dm_app_main PRIVATE dmcore)
target_compile_definitions(dm_app_main PRIVATE main=dm_main)
add_executable(vortex-inferno $<TARGET_OBJECTS:dm_app_main> ${CMAKE_CURRENT_SOURCE_DIR}/main_linux.c ${CMAKE_CURRENT_SOURCE_DIR}/launcher_linux.c ${CMAKE_CURRENT_SOURCE_DIR}/save_transfer.c ${DM_OVERLAY_HEADER})
target_include_directories(vortex-inferno PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_compile_definitions(vortex-inferno PRIVATE DM_PRODUCT_CODE="${DM_PRODUCT_CODE}" DM_LINUX_PORT_VERSION="${DM_LINUX_PORT_VERSION}")
target_link_libraries(vortex-inferno PRIVATE -Wl,--whole-archive dmcore -Wl,--no-whole-archive)
# 导出符号：崩溃回溯里 dladdr 能认出宿主函数；-z nostart-stop-gc 同安卓（HLE 表靠段起止符号）
# Export symbols so dladdr in crash backtraces can name host functions; -z nostart-stop-gc as Android (the HLE tables rely on section start/stop symbols)
target_link_options(vortex-inferno PRIVATE -Wl,--no-undefined -Wl,-z,nostart-stop-gc -Wl,--export-dynamic -Wl,-rpath,$ORIGIN/../lib)
install(TARGETS vortex-inferno RUNTIME DESTINATION bin)
