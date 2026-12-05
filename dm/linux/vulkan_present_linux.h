// SPDX-License-Identifier: MIT
// Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Linux（DM_LINUX）呈现端，接口同 dm/android/vulkan_present.h，窗口换成 SDL_Window。
 * Linux (DM_LINUX) presenter, same contract as dm/android/vulkan_present.h with an SDL_Window instead of an ANativeWindow.
 * 主线程：交来窗口；NULL 暂停呈现。只更新窗口快照，不调 Vulkan、不等 GPU。
 * Main thread: hand over the window; NULL suspends presentation. Only updates the snapshot; never calls Vulkan or waits for the GPU. */
struct SDL_Window;
void dm_linux_vk_set_window(struct SDL_Window *window);
/* 宿主线程：dm_main 之前初始化一次；shader_directory 里要有 .xgs。
 * Host thread: initialize once before dm_main; shader_directory must hold the .xgs bundles. */
int dm_linux_vk_initialize(const char *shader_directory, char *error, size_t bytes);
int dm_linux_vk_has_window(void);
#ifdef __cplusplus
}
#endif
