// La comparación de objetos de D2R-Rakanishu (N1v0k, MIT) sin el simulador de combate, la recomendación de equipo,
// la guía de builds ni el alcance de golpes en área: lo que esos módulos aportaban al tooltip queda desactivado.
// D2R-Rakanishu item comparison without the combat simulator, gear advice, build guide or melee splash: what those
// modules added to the tooltip is turned off.
#pragma once
#include <stdint.h>
#include <stddef.h>
#define DM_GEAR_DOTS_BOX 10
static inline const char *dm_sim_skill_tooltip(int skill) { (void)skill; return ""; }
static inline void dm_gear_dots_set(uint64_t frame, int dots, const float *box) { (void)frame; (void)dots; (void)box; }
#include <math.h>

// guía de builds (dm_build.c): sin habilidades clave | build guide: no key skills
enum { DM_BUILD_KEYS = 1 };
static inline int dm_build_keys_get(int *out, int n) { (void)out; (void)n; return 0; }
static inline int dm_build_session(void) { return 0; }

// alcance de golpes en área (dm_splash*.c): desactivado | melee splash: off
typedef int dm_splash_group;
typedef struct { int share, width, kind; } dm_splash_area;
static inline int dm_custom_splash_on(void) { return 0; }
static inline int dm_splash_weapon_type(uint64_t it, char *type, int *range) { (void)it; (void)type; (void)range; return -1; }
static inline dm_splash_group dm_splash_group_of(const char *type, int two_hands) { (void)type; (void)two_hands; return 0; }
static inline dm_splash_area dm_splash_area_of(dm_splash_group g, int cls, int str, int dex, int range) { (void)g; (void)cls; (void)str; (void)dex; (void)range; return (dm_splash_area){ 0, 0, 0 }; }

// recomendación de equipo y simulador (dm_gear*.c, dm_sim*.c): nunca hay datos | gear advice and combat sim: never any data
enum { DM_GEAR_NSTAT = 1, DM_SIM_MAXSKILL = 1 };
typedef struct { int ok, skill, cast, before, after, next; } dm_gear_frames;
typedef struct { dm_gear_frames main, recover, block; } dm_gear_tip;
typedef struct { double survival_hits, boss_share; } dm_gear_goal;
static inline void dm_gear_goal_get(int session, dm_gear_goal *g) { (void)session; g->survival_hits = 0; g->boss_share = 0; }
typedef struct { int ok, nworn, nafter; struct { int active[1]; } aft; } gear_swap_out;
enum { GEAR_OFF, GEAR_UNRATED, GEAR_PENDING, GEAR_SHOWN };
static const int sim_nbound = 0; static const int sim_bound[1] = { 0 };
static inline int gear_involved(uint64_t cand, const uint64_t *olds, int nold) { (void)cand; (void)olds; (void)nold; return 0; }
static inline void gear_swap(uint8_t *b, uint64_t pl, uint64_t cand, const uint64_t *olds, int nold, int sl, gear_swap_out *o) { (void)b; (void)pl; (void)cand; (void)olds; (void)nold; (void)sl; o->ok = 0; o->nworn = 0; o->nafter = 1; o->aft.active[0] = 0; }
static inline void gear_deltas(const gear_swap_out *o, int *d) { (void)o; d[0] = 0; }
static inline int gear_d(const gear_swap_out *o, int stat, int layer) { (void)o; (void)stat; (void)layer; return 0; }
static inline int gear_tip(uint8_t *b, uint64_t pl, uint64_t h, uint64_t cand, const uint64_t *olds, int nold, int sl, int omask, const int *gdelta, int charm, int *dots, const char **unrated) {
    (void)b; (void)pl; (void)h; (void)cand; (void)olds; (void)nold; (void)sl; (void)omask; (void)gdelta; (void)charm; (void)unrated; *dots = 0; return GEAR_OFF; }
static inline const dm_gear_tip *gear_shown(void) { return NULL; }
static inline void add_unrated(uint8_t *b, const char *why) { (void)b; (void)why; }
static inline uint64_t sim_tip_key(uint8_t *b, uint64_t pl, uint64_t h) { (void)b; (void)pl; return h; }
static inline int sim_list_idle(uint64_t it) { (void)it; return 0; }
static inline int sim_dual_class(uint8_t *b, int cls, uint64_t r, uint64_t l) { (void)b; (void)cls; (void)r; (void)l; return 0; }
static inline int sim_block_pair(uint8_t *b, uint64_t pl, uint64_t cand, const uint64_t *olds, int nold, int sl, int omask, const int *gdelta, int charm, int claws_after, int *bk) {
    (void)b; (void)pl; (void)cand; (void)olds; (void)nold; (void)sl; (void)omask; (void)gdelta; (void)charm; (void)claws_after; bk[0] = bk[1] = 0; return 0; }
