// Mínimo de los logros de D2R-Rakanishu que usa la transfiguración (dm_looks_store.c): este port no trae los logros,
// así que contar transfiguraciones / tintes no hace nada | Minimal achievements API used by transmog; this port has no achievements
#pragma once
#include <stdint.h>
enum { DM_FT_KILLS, DM_FT_SALES, DM_FT_GOLD, DM_FT_LOOKS, DM_FT_DYES, DM_FT_COUNTERS };
static inline void dm_feats_stage_count(int counter, uint64_t n) { (void)counter; (void)n; }
