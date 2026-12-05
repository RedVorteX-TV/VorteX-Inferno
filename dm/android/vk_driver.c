// SPDX-License-Identifier: MIT
// Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
// VorteX Inferno — driver gráfico (Vulkan) a elegir en Android.
// Sin nada elegido, el del sistema: volk abre libvulkan.so como siempre. Con un driver propio (p. ej. Mesa Turnip en formato AdrenoTools,
// copiado por el launcher a files/vk_drivers/<carpeta>/), libadrenotools abre otra copia del cargador de Vulkan del sistema que, en vez del
// driver de Qualcomm, carga ese. Si algo falla, se vuelve al del sistema y se apunta en boot.log.
// Variables (las pone el launcher): DM_VK_DRIVER_DIR = carpeta del driver (con «/» al final), DM_VK_DRIVER_LIB = su biblioteca
// (libraryName de meta.json), DM_NATIVE_LIB_DIR = nativeLibraryDir de la app (donde están los ganchos de adrenotools).
// Selectable Vulkan driver on Android: system by default (volk opens libvulkan.so); with a custom driver (e.g. Mesa Turnip, AdrenoTools
// package copied by the launcher into files/vk_drivers/<dir>/), libadrenotools opens a private libvulkan that loads it. Falls back to the system.
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <adrenotools/driver.h>

// Devuelve vkGetInstanceProcAddr del driver elegido, o NULL para usar el del sistema | custom driver's vkGetInstanceProcAddr, or NULL for the system
void *dm_android_vk_custom_gipa(void) {
    const char *dir = getenv("DM_VK_DRIVER_DIR"), *lib = getenv("DM_VK_DRIVER_LIB"), *hooks = getenv("DM_NATIVE_LIB_DIR");
    if (!dir || !*dir || !lib || !*lib) return NULL;
    if (!hooks || !*hooks) { fprintf(stderr, "[vk-driver] falta DM_NATIVE_LIB_DIR: uso el driver del sistema | missing DM_NATIVE_LIB_DIR: using the system driver\n"); return NULL; }
    char d[1024], h[1024];
    snprintf(d, sizeof d, "%s%s", dir, dir[strlen(dir) - 1] == '/' ? "" : "/");
    snprintf(h, sizeof h, "%s%s", hooks, hooks[strlen(hooks) - 1] == '/' ? "" : "/");
    fprintf(stderr, "[vk-driver] cargando driver propio | loading custom driver: %s%s\n", d, lib);
    void *handle = adrenotools_open_libvulkan(RTLD_NOW, ADRENOTOOLS_DRIVER_CUSTOM, NULL, h, d, lib, NULL, NULL);
    if (!handle) { const char *e = dlerror(); fprintf(stderr, "[vk-driver] adrenotools no pudo abrirlo (%s): uso el del sistema | could not open it: using the system driver\n", e ? e : "?"); return NULL; }
    void *gipa = dlsym(handle, "vkGetInstanceProcAddr");
    if (!gipa) { fprintf(stderr, "[vk-driver] sin vkGetInstanceProcAddr: uso el del sistema | no vkGetInstanceProcAddr: using the system driver\n"); return NULL; }
    fprintf(stderr, "[vk-driver] driver propio listo | custom driver ready\n");
    return gipa;
}
