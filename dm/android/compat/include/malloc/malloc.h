// 安卓构建：malloc_zone_statistics（宿主只用 size_in_use 作内存读数）= bionic mallinfo 的在用字节。
// Android build: malloc_zone_statistics (the host only uses size_in_use as a memory reading) = the in-use bytes from bionic mallinfo.
#pragma once
#include <malloc.h>
#include <stddef.h>
typedef struct { unsigned blocks_in_use; size_t size_in_use, max_size_in_use, size_allocated; } malloc_statistics_t;
static inline void malloc_zone_statistics(void *zone, malloc_statistics_t *s) {
#if defined(DM_LINUX) && defined(__GLIBC__)
#if __GLIBC_PREREQ(2, 33)
#define DM_MALLINFO2 1
#endif
#endif
#ifdef DM_MALLINFO2
    (void)zone; struct mallinfo2 mi = mallinfo2();   // glibc：mallinfo 的字段是 int，超过 2 GB 会回绕 | glibc: mallinfo's fields are int and wrap past 2 GB
#else
    (void)zone; struct mallinfo mi = mallinfo();
#endif
    s->blocks_in_use = 0; s->size_in_use = mi.uordblks; s->max_size_in_use = 0; s->size_allocated = mi.arena;
}
