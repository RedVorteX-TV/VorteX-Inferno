// SPDX-License-Identifier: MIT
// Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
// Contador de FPS en pantalla (VorteX Inferno), para los dos presentadores (dm/linux/vulkan_present_linux.cpp y dm/android/vulkan_present.cpp).
// Se activa con DM_FPS_COUNTER=1 (lo pone el launcher). Cuenta las imágenes que llegan a la pantalla (presentaciones) y cada medio segundo
// redibuja «NN FPS» en la CPU (fuente font8x8, de dominio público) en un búfer visible desde la CPU; después del blit del juego, una copia
// búfer → imagen lo pone en la esquina superior izquierda de la imagen del juego. Sin tuberías ni sombreadores: solo una copia de unos pocos KB.
// Formatos de 8 bits por canal (BGRA / RGBA / ABGR empaquetado) y A2B10G10R10 / A2R10G10B10; con otro formato no se dibuja (y se dice en el log).
// On-screen FPS counter for both presenters. DM_FPS_COUNTER=1 enables it (set by the launcher). Counts presents; every half second "NN FPS"
// is rasterised on the CPU (font8x8, public domain) into a host-visible buffer, and after the game blit a buffer-to-image copy puts it in the
// top-left corner of the game picture. No pipelines or shaders, just a copy of a few KB. 8-bit formats and 10-bit packed ones; others are skipped.
#pragma once
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include "../../linux/font8x8/font8x8_latin.h"

namespace dm_fps {
enum { MAXCH = 8, MAXS = 6, BW = (MAXCH * 8 + 6) * MAXS, BH = (8 + 6) * MAXS };
struct Overlay {
    int on = -1; VkDevice dev = VK_NULL_HANDLE; VkBuffer buf = VK_NULL_HANDLE; VkDeviceMemory mem = VK_NULL_HANDLE; uint8_t *map = nullptr;
    int s = 0, w = 0, h = 0; VkFormat fmt = VK_FORMAT_UNDEFINED; char text[16] = ""; uint64_t t0 = 0; unsigned frames = 0; bool failed = false, warned = false;
};
inline uint64_t now_ns() { timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return uint64_t(ts.tv_sec) * 1000000000ull + uint64_t(ts.tv_nsec); }
inline bool enabled(Overlay &o) { if (o.on < 0) { const char *e = getenv("DM_FPS_COUNTER"); o.on = e && atoi(e) != 0; } return o.on > 0; }
// Píxel en el formato de la imagen de destino | pixel in the destination format
inline bool pack(VkFormat f, uint8_t r, uint8_t g, uint8_t b, uint32_t &out) {
    switch (f) {
    case VK_FORMAT_B8G8R8A8_UNORM: case VK_FORMAT_B8G8R8A8_SRGB: out = uint32_t(b) | uint32_t(g) << 8 | uint32_t(r) << 16 | 0xff000000u; return true;
    case VK_FORMAT_R8G8B8A8_UNORM: case VK_FORMAT_R8G8B8A8_SRGB: case VK_FORMAT_A8B8G8R8_UNORM_PACK32: case VK_FORMAT_A8B8G8R8_SRGB_PACK32:
        out = uint32_t(r) | uint32_t(g) << 8 | uint32_t(b) << 16 | 0xff000000u; return true;
    case VK_FORMAT_A2B10G10R10_UNORM_PACK32: out = uint32_t(r) * 1023 / 255 | (uint32_t(g) * 1023 / 255) << 10 | (uint32_t(b) * 1023 / 255) << 20 | 3u << 30; return true;
    case VK_FORMAT_A2R10G10B10_UNORM_PACK32: out = uint32_t(b) * 1023 / 255 | (uint32_t(g) * 1023 / 255) << 10 | (uint32_t(r) * 1023 / 255) << 20 | 3u << 30; return true;
    default: return false;
    }
}
inline bool create(Overlay &o, VkPhysicalDevice phys, VkDevice dev) {
    if (o.dev == dev && o.map) return true;
    if (o.failed && o.dev == dev) return false;
    o.dev = dev; o.map = nullptr; o.failed = true;   // el búfer de un dispositivo anterior se deja (proceso corto, pocos KB) | an old device's buffer is left behind
    VkBufferCreateInfo bi{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO}; bi.size = VkDeviceSize(BW) * BH * 4; bi.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT; bi.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    if (vkCreateBuffer(dev, &bi, nullptr, &o.buf)) return false;
    VkMemoryRequirements mr; vkGetBufferMemoryRequirements(dev, o.buf, &mr);
    VkPhysicalDeviceMemoryProperties mp; vkGetPhysicalDeviceMemoryProperties(phys, &mp);
    const VkMemoryPropertyFlags want = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT; uint32_t type = UINT32_MAX;
    for (uint32_t i = 0; i < mp.memoryTypeCount; i++) if ((mr.memoryTypeBits & (1u << i)) && (mp.memoryTypes[i].propertyFlags & want) == want) { type = i; break; }
    if (type == UINT32_MAX) return false;
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO}; ai.allocationSize = mr.size; ai.memoryTypeIndex = type;
    if (vkAllocateMemory(dev, &ai, nullptr, &o.mem)) return false;
    if (vkBindBufferMemory(dev, o.buf, o.mem, 0)) return false;
    void *p = nullptr; if (vkMapMemory(dev, o.mem, 0, VK_WHOLE_SIZE, 0, &p) || !p) return false;
    o.map = static_cast<uint8_t *>(p); o.failed = false; o.text[0] = 0;
    return true;
}
inline void raster(Overlay &o, const char *t) {
    uint32_t bg = 0, fg = 0, sh = 0;
    pack(o.fmt, 16, 12, 10, bg); pack(o.fmt, 255, 214, 64, fg); pack(o.fmt, 0, 0, 0, sh);
    const int n = int(strlen(t)), s = o.s; o.w = (n * 8 + 6) * s; o.h = (8 + 6) * s;
    uint32_t *px = reinterpret_cast<uint32_t *>(o.map);
    for (int i = 0; i < o.w * o.h; i++) px[i] = bg;
    for (int c = 0; c < n; c++) {
        const unsigned char *g = font8x8_basic[uint8_t(t[c]) & 127];
        for (int gy = 0; gy < 8; gy++) for (int gx = 0; gx < 8; gx++) if (g[gy] >> gx & 1)
            for (int yy = 0; yy < s; yy++) for (int xx = 0; xx < s; xx++) {
                const int x = (3 + c * 8 + gx) * s + xx, y = (3 + gy) * s + yy;
                if (x + s / 2 + 1 < o.w && y + s / 2 + 1 < o.h) { uint32_t &d = px[(y + s / 2 + 1) * o.w + x + s / 2 + 1]; if (d == bg) d = sh; }   // sombra | shadow
                px[y * o.w + x] = fg;
            }
    }
}
// Después del blit del juego, con la imagen en TRANSFER_DST_OPTIMAL. gx, gy, gh = esquina y alto de la imagen del juego en la pantalla.
// After the game blit, image in TRANSFER_DST_OPTIMAL. gx, gy, gh = corner and height of the game picture on screen.
inline void record(Overlay &o, VkPhysicalDevice phys, VkDevice dev, VkCommandBuffer cmd, VkImage img, VkFormat fmt, VkExtent2D ext, int gx, int gy, int gh) {
    if (!enabled(o)) return;
    const uint64_t t = now_ns(); if (!o.t0) o.t0 = t; o.frames++;
    uint32_t probe; if (!pack(fmt, 0, 0, 0, probe)) { if (!o.warned) { fprintf(stderr, "[fps] formato de pantalla %d no soportado: sin contador | unsupported format, no counter\n", int(fmt)); o.warned = true; } return; }
    if (!create(o, phys, dev)) { if (!o.warned) { fprintf(stderr, "[fps] no se pudo crear el búfer: sin contador | buffer creation failed, no counter\n"); o.warned = true; } return; }
    int s = gh / 270; if (s < 1) s = 1; if (s > MAXS) s = MAXS;
    char txt[16];
    if (t - o.t0 >= 500000000ull || !o.text[0]) {
        const double fps = o.text[0] ? o.frames * 1e9 / double(t - o.t0) : 0;
        if (o.text[0]) { o.t0 = t; o.frames = 0; }
        snprintf(txt, sizeof txt, fps > 0 ? "%d FPS" : "-- FPS", int(fps + 0.5)); txt[MAXCH] = 0;
    } else snprintf(txt, sizeof txt, "%s", o.text);
    if (strcmp(txt, o.text) || s != o.s || fmt != o.fmt) { o.s = s; o.fmt = fmt; raster(o, txt); snprintf(o.text, sizeof o.text, "%s", txt); }
    const int x = gx + 4 * s, y = gy + 4 * s;
    if (x + o.w > int(ext.width) || y + o.h > int(ext.height)) return;
    VkMemoryBarrier mb{VK_STRUCTURE_TYPE_MEMORY_BARRIER}; mb.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT; mb.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
    vkCmdPipelineBarrier(cmd, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 1, &mb, 0, nullptr, 0, nullptr);
    VkBufferImageCopy r{}; r.bufferOffset = 0; r.bufferRowLength = uint32_t(o.w); r.bufferImageHeight = uint32_t(o.h);
    r.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1}; r.imageOffset = {x, y, 0}; r.imageExtent = {uint32_t(o.w), uint32_t(o.h), 1};
    vkCmdCopyBufferToImage(cmd, o.buf, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &r);
}
}  // namespace dm_fps
