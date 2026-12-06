// SPDX-License-Identifier: MIT
// Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
// Sonda de red (solo diagnóstico, solo lectura): DM_NETPROBE=<archivo>.
// El cliente envía sus paquetes a través de un objeto de conexión global en main+0x2da6438 (método virtual +0x30 = enviar,
// ver main+0x2cfc00). El objeto vive en .bss y su vtable se pone en tiempo de ejecución según el modo (un jugador / online).
// Cada fotograma (dm_world_pump) se lee su puntero de vtable; cuando cambia, se registra la vtable (offsets dentro de main)
// y los primeros campos del objeto. Sin DM_NETPROBE no hace nada.
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include <pthread.h>
#include "dm.h"

#define NP_SRV 0x2d863d8u
static pthread_mutex_t g_np_lk = PTHREAD_MUTEX_INITIALIZER;
static uint8_t *g_np_b;
static uint64_t g_np_n[8];

#define NP_CONN 0x2da6438u

static FILE *g_np; static int g_np_init;
static uint64_t g_np_vptr = ~0ull, g_np_frames;

static uint64_t np_main_size(void) {   // tamaño aproximado del módulo main para decidir si un puntero cae dentro
    return 0x3000000ull;
}
static void np_ptr(uint8_t *b, uint64_t v) {
    if (v >= (uint64_t)(uintptr_t)b && v < (uint64_t)(uintptr_t)b + np_main_size()) fprintf(g_np, "main+%#llx", (unsigned long long)(v - (uint64_t)(uintptr_t)b));
    else fprintf(g_np, "%#llx", (unsigned long long)v);
}

// Puntos de observación 24-28 (patch_nso.py, solo en la copia de prueba). regs = x0..x8 en la entrada.
static void np_span_line(int id, const char *what, uint64_t self, int has_client, uint32_t client, uint64_t span) {
    uint64_t lo = 0, hi = 0; uint32_t len = 0;
    if (span) { lo = ((const uint64_t *)(uintptr_t)span)[0]; hi = ((const uint64_t *)(uintptr_t)span)[1]; if (id == 24) hi += lo; }   // el buzón del cliente usa {puntero, longitud}
    if (lo && hi > lo && hi - lo < 0x100000) len = (uint32_t)(hi - lo);
    if (!g_np) return;
    pthread_mutex_lock(&g_np_lk);
    uint64_t k = ++g_np_n[id - 24];
    if (k <= 4000 || (k & 1023) == 0) {   // tope para no llenar el disco con el tráfico de cada tick
        struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
        fprintf(g_np, "{\"t\":%.4f,\"g\":%d,\"w\":\"%s\",\"n\":%llu,\"self\":\"", ts.tv_sec + ts.tv_nsec / 1e9, id, what, (unsigned long long)k); np_ptr(g_np_b, self);
        fputs("\"", g_np);
        if (has_client) fprintf(g_np, ",\"cli\":%u", client);
        fprintf(g_np, ",\"len\":%u,\"hex\":\"", len);
        static uint32_t hx; if (!hx) { const char *e = getenv("DM_NETPROBE_HEX"); hx = e && atoi(e) > 0 ? (uint32_t)atoi(e) : 48; }   // DM_NETPROBE_HEX=<n>: bytes por paquete en el registro (48)
        for (uint32_t i = 0; i < len && i < hx; i++) fprintf(g_np, "%02x", ((const uint8_t *)(uintptr_t)lo)[i]);
        fputs("\"}\n", g_np); fflush(g_np);
    }
    pthread_mutex_unlock(&g_np_lk);
}
static void nb_seed_release(uint8_t *b); static void nb_on_c2s(uint64_t *r); static void nb_on_s2c(uint64_t *r); static void nb_on_vt4(uint64_t *r); static void nb_start(void); static void nb_pump(uint8_t *b);
static void np_g24(const uint64_t *r) { np_span_line(24, "s2c_inbox", r[0], 0, 0, r[1]); }
void dm_stash_split_c2s(const uint64_t *regs);   // dm_elysium.c: alijo compartido aparte para los normales (también necesita este punto)
static void np_g25(const uint64_t *r) { dm_stash_split_c2s(r); np_span_line(25, "c2s_inbox", r[0], 1, (uint32_t)r[1], r[2]); nb_on_c2s((uint64_t *)(uintptr_t)r); }
static void np_g26(const uint64_t *r) { np_span_line(26, "S.vt5", r[0], 1, (uint32_t)r[1], r[2]); nb_on_s2c((uint64_t *)(uintptr_t)r); }
static void np_g27(const uint64_t *r) { np_span_line(27, "S.vt6", r[0], 1, (uint32_t)r[1], 0); }
static void nb_on_save(const uint64_t *r);
static void np_g29(const uint64_t *r) { nb_on_save(r); }
static void np_g28(const uint64_t *r) { np_span_line(28, "S.vt4", r[0], 1, (uint32_t)r[1], 0); nb_on_vt4((uint64_t *)(uintptr_t)r); }
static void np_hook(void) {
    void (*fn[6])(const uint64_t *) = {np_g24, np_g25, np_g26, np_g27, np_g28, np_g29};
    for (int i = 0; i < 6; i++) {
        if (gate_obs_present(24 + i)) gate_obs_set(24 + i, fn[i]);
        else LOG("【红】DM_NETPROBE: el paquete no tiene el punto de observación %d (hace falta el paquete de ~/vortex-netprobe)", 24 + i);
    }
}

void dm_netprobe_pump(uint8_t *b) {
    // Se activa con DM_NET_HOST / DM_NET_JOIN (multijugador) o DM_NETPROBE=<archivo> (registro de tráfico para pruebas); sin ninguno no hace nada.
    static int active;
    if (!g_np_init) { g_np_init = 1; const char *p = getenv("DM_NETPROBE"), *h = getenv("DM_NET_HOST"), *j = getenv("DM_NET_JOIN");
        if (p && *p) { g_np = fopen(p, "w"); if (g_np) LOG("DM_NETPROBE → %s", p); else LOG("【红】DM_NETPROBE: no puedo abrir %s", p); }
        if (g_np || (h && *h) || (j && *j)) { active = 1; g_np_b = b; np_hook(); nb_start(); } }
    if (!active || !b) return;
    g_np_frames++;
    nb_pump(b);
    if (!g_np) return;
    uint64_t *obj = (uint64_t *)(uintptr_t)(b + NP_CONN), vp = obj[0];
    { static uint32_t lc = ~0u, ls = ~0u; uint32_t cm = *(uint32_t *)(uintptr_t)(b + NP_CONN + 0x14), sm = *(uint32_t *)(uintptr_t)(b + NP_SRV + 0x20038);
      if (cm != lc || sm != ls) { lc = cm; ls = sm; pthread_mutex_lock(&g_np_lk); fprintf(g_np, "{\"frame\":%llu,\"modes\":{\"C\":%u,\"S\":%u}}\n", (unsigned long long)g_np_frames, cm, sm); fflush(g_np); pthread_mutex_unlock(&g_np_lk); } }
    if (vp == g_np_vptr) return;
    g_np_vptr = vp;
    pthread_mutex_lock(&g_np_lk);
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    fprintf(g_np, "{\"t\":%.3f,\"frame\":%llu,\"vptr\":\"", ts.tv_sec + ts.tv_nsec / 1e9, (unsigned long long)g_np_frames); np_ptr(b, vp); fputs("\"", g_np);
    if (vp) {
        fputs(",\"vtable\":[", g_np);
        const uint64_t *vt = (const uint64_t *)(uintptr_t)vp;
        for (int i = 0; i < 16; i++) { if (i) fputc(',', g_np); fputc('"', g_np); np_ptr(b, vt[i]); fputc('"', g_np); }
        fputs("]", g_np);
    }
    fprintf(g_np, ",\"C_mode\":%u,\"S_mode\":%u", *(uint32_t *)(uintptr_t)(b + NP_CONN + 0x14), *(uint32_t *)(uintptr_t)(b + NP_SRV + 0x20038));
    fputs(",\"obj\":[", g_np);
    for (int i = 0; i < 12; i++) { if (i) fputc(',', g_np); fputc('"', g_np); np_ptr(b, obj[i]); fputc('"', g_np); }
    fputs("]}\n", g_np); fflush(g_np);
    pthread_mutex_unlock(&g_np_lk);
}

// ======================= Puente de red multijugador (experimental) =======================
// DM_NET_HOST=<puerto>   anfitrión: escucha en TCP; lo del invitado entra al servidor como cliente DM_NET_CID (1 por defecto)
//                        por 0x8418cc(S, cid, {ini, fin}); lo que el servidor manda a ese cliente (S.vt5, punto 26) sale por el socket.
// DM_NET_JOIN=<ip:puerto> invitado: lo que su cliente manda al servidor local (punto 25, cliente 0) se reenvía también al anfitrión;
//                        lo que llega del anfitrión entra al buzón del cliente 0x8415e4(C, {ini, fin}); lo que su servidor local
//                        manda al cliente 0 se descarta (punto 26: se cambia el nº de cliente a uno inexistente).
// Marco en el socket: u32 longitud (LE) + bytes. Todo se registra en DM_NETPROBE si está puesto.
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <arpa/inet.h>
#include <unistd.h>
#include <errno.h>
#include <sys/stat.h>
#include "game_addrs.h"
#include "dm_vortex_version.h"
#include "dm_netproto.h"
#include "dm_i18n.h"
#if __has_include("dm_online.h")   // VX_ONLINE: online por Internet sin servidores; quitarlo = borrar dm_online.h (docs/ONLINE.md)
#define VXO_LOG(...) LOG("[netbridge] " __VA_ARGS__)
#include "dm_online.h"
#endif
#include <netdb.h>
#include <fcntl.h>
#include <sys/time.h>
#include <dirent.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <sys/uio.h>
#include <sys/select.h>
// ---- Saludo (protocolo NB_PROTO; igual en Linux y Android: solo código común y constantes del juego) ----
//  invitado → 'H' {u8 proto, char juego[40], char port[32], char plataforma[16]}   al conectar (port = DM_VORTEX_VERSION: tiene que coincidir)
//  anfitrión → 'W' {u8 proto, u8 en_partida, u8 elysium, char nombre[16]}        o 'X' "motivo" y corta
//  invitado → 'J' {u8 elysium, char nombre[16]}   al unirse (nombre sacado de su .d2s, modo de su sw_elysium.txt)
//  anfitrión → 'A' (aceptado) o 'X' "motivo". Hasta 'A' el anfitrión no mete nada del invitado en su servidor, y el invitado
//  retiene lo que manda su cliente; si lo rechazan, reinyecta en su cliente lo que su servidor local le había mandado y juega solo.
//  Protocolo 4 (partidas con opciones; ver docs/MULTIJUGADOR.md):
//  - 'W' lleva además {u8 reto[16], u8 con_contraseña, u8 nivel_mínimo}. Con contraseña, el invitado contesta 'K' {u8 hmac[32]} =
//    HMAC-SHA256(contraseña, reto) y el anfitrión responde 'k' (vale) o 'X'. La contraseña nunca viaja. 3 fallos seguidos desde una IP → espera.
//  - 'J' lleva además {u8 nivel}. El anfitrión lo comprueba y, si pide nivel mínimo, lo vuelve a comprobar con el .d2s que sube el invitado
//    (+0x1b) antes de meter nada en su servidor.
//  - 'X' lleva «#código|a|b» (dm_netproto.h); cada lado lo traduce a su idioma.
//  Protocol 4: 'W' adds a challenge, a password flag and the minimum level; 'K' answers the challenge (HMAC-SHA256), 'k' = ok; 'J' adds the
//  level, re-checked against the uploaded .d2s; 'X' carries a reason code.
#define NB_PROTO DM_NET_PROTO   // dm_vortex_version.h
#if defined(__ANDROID__)
#define NB_PLAT "android"
#elif defined(__linux__)
#define NB_PLAT "linux"
#else
#define NB_PLAT "?"
#endif
// Guardado al recoger un objeto: NB_PICK_DELAY s después del 0x16 (el servidor ya lo ha procesado: va a 25 tics/s) y como mucho uno cada
// NB_PICK_MIN s por jugador. Si el anfitrión se cae, lo recogido desde el último guardado se pierde: cuanto más cortos, menor la ventana.
// Save on item pickup: NB_PICK_DELAY s after the 0x16, at most one every NB_PICK_MIN s per player (a host crash loses what was picked since).
#define NB_PICK_DELAY 0.5
#define NB_PICK_MIN 2.0
#define NB_PORT DM_VORTEX_VERSION   // versión de VorteX Inferno (dm_vortex_version.h): se exige igual, como NB_PROTO y el juego

// at = llegada (CLOCK_MONOTONIC, s); peer = plaza del invitado que lo mandó (anfitrión; -1 = ninguna); internal = marco puesto por el propio puente
typedef struct np_frame { struct np_frame *next; double at; int peer; int internal; uint32_t len; uint8_t data[]; } np_frame;
static int g_nb_mode; static int g_nb_host_id = -1; static double g_nb_pick_due, g_nb_pick_last;            // modo: 0 nada, 1 anfitrión, 2 invitado; pick = autoguardado del anfitrión
static volatile int g_nb_fd = -1;         // invitado: socket conectado con el anfitrión
// ---- Anfitrión: una ficha por invitado (hasta DM_NET_MAX_PLAYERS - 1 a la vez) ----
// Todo lo que el puente hacía con UN invitado (saludo, contraseña, nivel mínimo, Elysium, semilla del mapa, sincronía de posición,
// autoguardado al recoger, copia de su .d2s) va ahora por ficha. Cada conexión tiene su nº de cliente de transporte (nunca se repite:
// uno nuevo por conexión y por cada nueva entrada en la partida). La plaza la ocupa el hilo que acepta (used = 1) y la suelta el hilo
// principal al procesar el marco interno 'Z' (conexión cerrada), que es lo último que llega de esa conexión.
// Host: one record per guest (up to DM_NET_MAX_PLAYERS - 1 at once); everything the bridge did for ONE guest is now per record.
#define NB_PEERS (DM_NET_MAX_PLAYERS - 1)
typedef struct nb_peer {
    volatile int used, fd; pthread_mutex_t wlk;
    uint32_t cid; int joins;                      // cliente de transporte; entradas en la partida por esta conexión
    volatile int hs; char name[17]; volatile int left; volatile int gid; uint32_t uid;   // saludo 0/1/2; personaje; salió (0x69); id de cliente del juego; id de su unidad
    int pass_ok; uint8_t nonce[DM_NET_NONCE]; uint32_t ip;
    int lvl_wait; double lvl_t0; struct np_frame *lv_h, *lv_t;
    double pick_due, pick_last;
    int ps_on, still; uint32_t ps_id; uint16_t ps_x, ps_y; double ps_until, ps_kick, ps_lastmove; unsigned ps_nkick, ps_nfix;
} nb_peer;
static nb_peer g_nb_pe[NB_PEERS];
static uint32_t g_nb_next_cid = 1;
static int nb_open_peers(void) { int k = 0; for (int i = 0; i < NB_PEERS; i++) if (g_nb_pe[i].used) k++; return k; }
static int nb_in_peers(void) { int k = 0; for (int i = 0; i < NB_PEERS; i++) if (g_nb_pe[i].used && g_nb_pe[i].hs == 2 && !g_nb_pe[i].left) k++; return k; }
static nb_peer *nb_peer_cid(uint32_t cid) { for (int i = 0; i < NB_PEERS; i++) if (g_nb_pe[i].used && g_nb_pe[i].cid == cid) return &g_nb_pe[i]; return NULL; }
static pthread_mutex_t g_nb_qlk = PTHREAD_MUTEX_INITIALIZER, g_nb_wlk = PTHREAD_MUTEX_INITIALIZER;
static np_frame *g_nb_qh, *g_nb_qt;
static uint64_t g_nb_in, g_nb_out, g_nb_drop;
void dm_game_notice(uint8_t *main_base, const char *text); const char *dm_save_workdir(void); int dm_elysium_active(void);
static char *g_nb_notice;   // aviso pendiente para el jugador (se muestra en partida)
static int g_nb_link;                // invitado: enlazado con un anfitrión (lo pone la conexión, lo quita solo el hilo principal al procesar el rechazo / la pérdida)
static int g_nb_exit_req;            // invitado: pedir «Guardar y salir» (perdió el mundo del anfitrión)
static int g_nb_js; static volatile int g_nb_ghost_pass; static int g_nb_ghost_done;   /* ghost_done: el invitado ya dejó su partida local */                  // invitado: 0 esperando bienvenida, 1 bienvenida recibida, 3 aceptado, 4 rechazado (juega solo)
static int g_nb_host_ely = -1;       // invitado: modo de la partida del anfitrión
// Semilla del mapa (.d2s +0x9b). La partida local del invitado genera el mapa con la semilla de SU personaje, y su cliente usa las
// salas de esa partida local: con otra semilla que la del anfitrión, el campamento del Acto 1 está en otro sitio y el primer paquete del
// anfitrión que nombra una sala (0x07, revelar sala) no la encuentra → nulo y cierre en main+0x52e698 (Freya en la Thor, 3 de 3).
// En las pruebas de Linux no salía porque Lucia y Kiara tienen la misma semilla. Arreglo: el anfitrión manda su semilla en la
// bienvenida 'W' y el invitado la pone en la subida de su personaje (0x6c) a su servidor local, antes de que se genere el mapa.
// Map seed (.d2s +0x9b): the guest's local game builds the map from its own character's seed and its client uses that game's rooms;
// with a seed other than the host's, the host's first room packet finds no room → crash. The host sends its seed in 'W' and the
// guest writes it into its character upload (0x6c) to its local server, before the map is built.
static uint32_t g_nb_my_seed;        // anfitrión: semilla de su personaje (de su propia subida 0x6c); 0 = aún no se sabe
static uint32_t g_nb_host_seed;      // invitado: semilla del anfitrión (de 'W'); 0 = no la mandó
static uint32_t g_nb_seed_orig;      // invitado: semilla original de su personaje si se cambió (0 = no se cambió)
static np_frame *g_nb_sb_h, *g_nb_sb_t; static uint32_t g_nb_sb_size, g_nb_sb_got; static int g_nb_sb_on, g_nb_sb_ready; static double g_nb_sb_t0;   // invitado: subida retenida para cambiar la semilla
static const char *g_nb_local_x;     // invitado: rechazo decidido aquí (no por el anfitrión), pendiente para el bombeo
enum { NB_D2S_SEED = 0x9b, NB_D2S_CKS = 0x0c };
// Opciones de la partida (anfitrión): DM_NET_NAME, DM_NET_PASS, DM_NET_MINLVL, DM_NET_MAX (las pone el launcher) | game options (host)
static char g_nb_gname[4 * DM_NET_NAME_MAX + 1], g_nb_pass[4 * DM_NET_PASS_MAX + 1]; static int g_nb_minlvl, g_nb_max = DM_NET_DEFAULT_PLAYERS;
static volatile int g_nb_diff = -1;  // anfitrión: dificultad de su partida (S2C 0x01, byte 1: 0 normal, 1 pesadilla, 2 infierno); -1 = aún no está en partida
static int nb_es(void) { int g = dm_lang_group(); return g == DM_LG_ES || g == DM_LG_MX; }   // textos del puente: español o inglés | bridge texts: Spanish or English
// Intentos fallidos de contraseña por IP (anfitrión): a partir del 3.º seguido hay que esperar 5, 10, 20, 40 y 60 s | failed password attempts per IP
typedef struct { uint32_t ip; int fails; double until; } nb_fail_t;
static nb_fail_t g_nb_fail[16]; static pthread_mutex_t g_nb_flk = PTHREAD_MUTEX_INITIALIZER;
static int nb_fail_wait(uint32_t ip); static int nb_fail_note(uint32_t ip, int bad); static int nb_d2s_head(const uint8_t *p, uint64_t n);
static np_frame *g_nb_hold_h, *g_nb_hold_t, *g_nb_loc_h, *g_nb_loc_t;   // invitado: C2S retenido / S2C local retenido (hilo principal)
static uint8_t g_nb_jd2s[0x200]; static uint32_t g_nb_jd2s_n; static int g_nb_jsent;
static np_frame *nb_frame(const uint8_t *p, uint32_t n) { np_frame *f = malloc(sizeof *f + n); if (f) { f->next = NULL; f->at = 0; f->peer = -1; f->internal = 0; f->len = n; memcpy(f->data, p, n); } return f; }
static void nb_push(np_frame **h, np_frame **t, np_frame *f) { if (!f) return; if (*t) (*t)->next = f; else *h = f; *t = f; }
static void nb_free_list(np_frame **h, np_frame **t) { for (np_frame *f = *h, *n; f; f = n) { n = f->next; free(f); } *h = *t = NULL; }

static void nb_log(const char *fmt, const char *s) { LOG("[netbridge] %s %s", fmt, s ? s : ""); if (g_np) { pthread_mutex_lock(&g_np_lk); fprintf(g_np, "{\"nb\":\"%s %s\"}\n", fmt, s ? s : ""); fflush(g_np); pthread_mutex_unlock(&g_np_lk); } }
static int nb_readn(int fd, void *p, size_t n) { uint8_t *b = p; while (n) { ssize_t r = recv(fd, b, n, 0); if (r <= 0) { if (r < 0 && errno == EINTR) continue; return -1; } b += r; n -= (size_t)r; } return 0; }
static double nb_now(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec + ts.tv_nsec / 1e9; }
// Opciones del socket del puente (los dos lados): sin retraso de Nagle; envío con tope de 10 s (un par que deja de leer —app en segundo
// plano, wifi caída sin aviso— ya no puede dejar colgado al hilo que envía, que puede ser el del juego o el del servidor: pasado el tope
// se corta como una pérdida de conexión); y keepalive + TCP_USER_TIMEOUT para notar en ~30 s un par muerto aunque no llegue nada.
// Bridge socket options (both sides): no Nagle; sends capped at 10 s (a peer that stops reading —app in background, wifi gone without notice—
// can no longer hang the sending thread, which may be the game's or the server's: past the cap it is cut like a lost connection);
// keepalive + TCP_USER_TIMEOUT to notice a dead peer in ~30 s even when nothing arrives.
static void nb_sockopts(int fd) {
    int one = 1; setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    struct timeval tv = {2, 0}; setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    setsockopt(fd, SOL_SOCKET, SO_KEEPALIVE, &one, sizeof one);
#ifdef TCP_KEEPIDLE
    int idle = 10, intvl = 5, cnt = 4; setsockopt(fd, IPPROTO_TCP, TCP_KEEPIDLE, &idle, sizeof idle);
    setsockopt(fd, IPPROTO_TCP, TCP_KEEPINTVL, &intvl, sizeof intvl); setsockopt(fd, IPPROTO_TCP, TCP_KEEPCNT, &cnt, sizeof cnt);
#endif
#ifdef TCP_USER_TIMEOUT
    unsigned ut = 30000; setsockopt(fd, IPPROTO_TCP, TCP_USER_TIMEOUT, &ut, sizeof ut);
#endif
    const char *tb = getenv("DM_NET_TEST_SOCKBUF");   // prueba: búferes pequeños para llenarlos enseguida (probar el tope de envío)
    if (tb && atoi(tb) > 0) { int n = atoi(tb); setsockopt(fd, SOL_SOCKET, SO_SNDBUF, &n, sizeof n); setsockopt(fd, SOL_SOCKET, SO_RCVBUF, &n, sizeof n); }
}
// Cabecera y datos en UNA sola llamada (sendmsg con dos trozos): con TCP_NODELAY, dos send() salían como dos paquetes por mensaje
// (el doble de paquetes y de tiempo de antena en la wifi). Mismo formato en el socket: u32 longitud (LE) + bytes.
// Header and payload in ONE call (sendmsg, two iovecs): with TCP_NODELAY two send() calls went out as two packets per message.
static void nb_send_on(volatile int *fdp, pthread_mutex_t *lk, const uint8_t *p, uint32_t len) {
    int fd = *fdp; if (fd < 0 || !len) return;
    pthread_mutex_lock(lk);
    uint8_t hdr[4] = {len & 0xff, len >> 8 & 0xff, len >> 16 & 0xff, len >> 24 & 0xff};
    struct iovec iov[2] = {{hdr, 4}, {(void *)p, len}}; struct msghdr mh = {.msg_iov = iov, .msg_iovlen = 2}; int bad = 0; const double t0 = nb_now();
    while (mh.msg_iovlen) {
        // tope total de 10 s: SO_SNDTIMEO (2 s) solo despierta la llamada; si sale por él con algo enviado, sendmsg devuelve un trozo y no -1
        // 10 s cap in total: SO_SNDTIMEO (2 s) only wakes the call up; when it fires after sending something sendmsg returns a part, not -1
        if (nb_now() - t0 > 10) { errno = EAGAIN; bad = 1; break; }
        ssize_t w = sendmsg(fd, &mh, MSG_NOSIGNAL);
        if (w < 0) { if (errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK) continue; bad = 1; break; }
        while (mh.msg_iovlen && (size_t)w >= mh.msg_iov[0].iov_len) { w -= (ssize_t)mh.msg_iov[0].iov_len; mh.msg_iov++; mh.msg_iovlen--; }   // envío parcial: seguir donde se quedó
        if (mh.msg_iovlen) { mh.msg_iov[0].iov_base = (uint8_t *)mh.msg_iov[0].iov_base + w; mh.msg_iov[0].iov_len -= (size_t)w; }
    }
    if (bad) { nb_log(errno == EAGAIN || errno == EWOULDBLOCK ? "el otro lado no lee desde hace 10 s; corto" : "error al enviar; corto", NULL);
        shutdown(fd, SHUT_RDWR); if (*fdp == fd) *fdp = -1; }   // shutdown despierta al hilo que recibe y él cierra; close() lo dejaba colgado en recv()
    else g_nb_out++;
    pthread_mutex_unlock(lk);
}
static void nb_send(const uint8_t *p, uint32_t len) { nb_send_on(&g_nb_fd, &g_nb_wlk, p, len); }                 // invitado → anfitrión
static void nb_psend(nb_peer *P, const uint8_t *p, uint32_t len) { if (P) nb_send_on(&P->fd, &P->wlk, p, len); }   // anfitrión → ese invitado
// ---- Ping (marco de control 0xff 'P' {u8 respuesta, u64 t_ns}): cada segundo cada lado manda uno y el otro lo devuelve al momento desde
//      su hilo de recepción (sin pasar por la cola del juego), así el tiempo medido es solo el de la red. Cada 5 s se registra mín / media / máx.
//      Un otro lado sin ping (versiones anteriores) lo ignora: los marcos de control desconocidos no hacen nada.
//      Ping: every second each side sends one, the other echoes it at once from its receive thread; min / mean / max logged every 5 s.
static pthread_mutex_t g_nb_stlk = PTHREAD_MUTEX_INITIALIZER;
static double g_nb_rtt_min = 1e9, g_nb_rtt_max, g_nb_rtt_sum; static int g_nb_rtt_n;
static void nb_ping_send(nb_peer *P, int reply, uint64_t t) {   // P = NULL: invitado → anfitrión
    uint8_t m[11] = {0xff, 'P', (uint8_t)reply}; for (int i = 0; i < 8; i++) m[3 + i] = (uint8_t)(t >> (8 * i)); if (P) nb_psend(P, m, sizeof m); else nb_send(m, sizeof m);
}
static int nb_ping_rx(nb_peer *P, const uint8_t *d, uint32_t n) {   // hilo de recepción: 1 si era un ping (ya atendido)
    if (n != 11 || d[0] != 0xff || d[1] != 'P') return 0;
    uint64_t t = 0; for (int i = 0; i < 8; i++) t |= (uint64_t)d[3 + i] << (8 * i);
    if (!d[2]) { nb_ping_send(P, 1, t); return 1; }
    double ms = (nb_now() * 1e9 - (double)t) / 1e6; if (ms < 0 || ms > 60000) return 1;
    pthread_mutex_lock(&g_nb_stlk); if (ms < g_nb_rtt_min) g_nb_rtt_min = ms; if (ms > g_nb_rtt_max) g_nb_rtt_max = ms; g_nb_rtt_sum += ms; g_nb_rtt_n++; pthread_mutex_unlock(&g_nb_stlk);
    return 1;
}
static void nb_qpush_internal(int peer, const uint8_t *m, uint32_t n) {   // marco interno (del propio puente) a la cola del hilo principal
    np_frame *f = nb_frame(m, n); if (!f) return; f->peer = peer; f->internal = 1; f->at = nb_now();
    pthread_mutex_lock(&g_nb_qlk); nb_push(&g_nb_qh, &g_nb_qt, f); pthread_mutex_unlock(&g_nb_qlk); }
static void *nb_rx(void *arg) {   // arg = ficha del invitado (anfitrión) o NULL (invitado: conexión con el anfitrión)
    nb_peer *P = arg; const int myfd = P ? P->fd : g_nb_fd, pi = P ? (int)(P - g_nb_pe) : -1; if (myfd < 0) return NULL;
    for (;;) {
        int fd = myfd;
        uint8_t hdr[4]; if (nb_readn(fd, hdr, 4)) break;
        uint32_t len = hdr[0] | hdr[1] << 8 | hdr[2] << 16 | (uint32_t)hdr[3] << 24;
        if (!len || len > 0x10000) { nb_log("marco inválido; corto", NULL); break; }
        np_frame *f = malloc(sizeof *f + len); if (!f) break; f->next = NULL; f->len = len; f->peer = pi; f->internal = 0;
        if (nb_readn(fd, f->data, len)) { free(f); break; }
        if (nb_ping_rx(P, f->data, len)) { free(f); continue; }
        f->at = nb_now();
        pthread_mutex_lock(&g_nb_qlk); if (g_nb_qt) g_nb_qt->next = f; else g_nb_qh = f; g_nb_qt = f; pthread_mutex_unlock(&g_nb_qlk);
    }
    if (P) { char m[64]; snprintf(m, sizeof m, "(%s, plaza %d)", P->name[0] ? P->name : "sin personaje", pi); nb_log("conexión cerrada", m); if (P->fd == myfd) P->fd = -1; }
    else { nb_log("conexión cerrada", NULL); if (g_nb_fd == myfd) g_nb_fd = -1; }
    close(myfd);
    if (P) {   // anfitrión
        if (P->hs == 2 && !P->left) {   // corte sin aviso: el servidor guarda y saca al invitado como si hubiera salido (0x69); marco interno 0xff 'L'
            uint8_t m[3] = {0xff, 'L', (uint8_t)P->cid}; nb_qpush_internal(pi, m, 3); nb_log("anfitrión: el invitado se cortó; lo saco de la partida guardándolo:", P->name); }
        uint8_t z[2] = {0xff, 'Z'}; nb_qpush_internal(pi, z, 2);   // y lo último de esta conexión: soltar la plaza
        return NULL; }
    if (g_nb_mode == 2 && g_nb_js != 4) {   // invitado: tratar la pérdida como un rechazo (lo procesa el hilo principal, en orden detrás de lo ya recibido)
        static const char why[] = "\xffX#12||"; /* DM_NX_LOST */ np_frame *f = nb_frame((const uint8_t *)why, sizeof why - 1); pthread_mutex_lock(&g_nb_qlk); nb_push(&g_nb_qh, &g_nb_qt, f); pthread_mutex_unlock(&g_nb_qlk); }
    return NULL;
}
// Clave de la IP del otro lado para la espera tras fallos de contraseña: la IPv4 tal cual; de una IPv6, su /64 (quien tiene una IPv6
// suele tener la /64 entera y podría ir cambiando de dirección). | peer key for the password-failure wait: the IPv4, or an IPv6's /64.
static uint32_t nb_peer_key(const struct sockaddr_storage *a) {
    if (a->ss_family == AF_INET) return ((const struct sockaddr_in *)a)->sin_addr.s_addr;
    const uint8_t *b = ((const struct sockaddr_in6 *)a)->sin6_addr.s6_addr; static const uint8_t m4[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xff, 0xff};
    if (!memcmp(b, m4, 12)) { uint32_t v; memcpy(&v, b + 12, 4); return v; }
    uint32_t h = 2166136261u; for (int i = 0; i < 8; i++) h = (h ^ b[i]) * 16777619u; return h | 1;
}
static void *nb_listen(void *arg) {
    // IPv6 y IPv4 en el mismo socket (IPV6_V6ONLY=0): así entra también un invitado por IPv6 (online sin NAT, Tailscale...). Si el
    // sistema no tiene IPv6, solo IPv4 como antes. | IPv6 + IPv4 on one socket; IPv4 only if the system has no IPv6.
    int port = (int)(intptr_t)arg, ls = socket(AF_INET6, SOCK_STREAM, 0), one = 1, zero = 0, okb = 0;
    if (ls >= 0) { setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one); setsockopt(ls, IPPROTO_IPV6, IPV6_V6ONLY, &zero, sizeof zero);
        struct sockaddr_in6 a6 = {.sin6_family = AF_INET6, .sin6_port = htons((uint16_t)port), .sin6_addr = in6addr_any};
        okb = !bind(ls, (struct sockaddr *)&a6, sizeof a6); if (!okb) { close(ls); ls = -1; } }
    if (ls < 0) { ls = socket(AF_INET, SOCK_STREAM, 0); setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
        struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port), .sin_addr.s_addr = htonl(INADDR_ANY)};
        okb = ls >= 0 && !bind(ls, (struct sockaddr *)&a, sizeof a); }
    if (ls < 0 || !okb || listen(ls, 4)) { nb_log("no puedo escuchar en el puerto", getenv("DM_NET_HOST")); return NULL; }
    nb_log("anfitrión escuchando en el puerto", getenv("DM_NET_HOST"));
    for (;;) {   // hasta g_nb_max - 1 invitados a la vez, cada uno en su plaza y con su propio nº de cliente de transporte
        struct sockaddr_storage pa; socklen_t pl = sizeof pa; int fd = accept(ls, (struct sockaddr *)&pa, &pl); if (fd < 0) { if (errno == EINTR) continue; nb_log("accept falló", NULL); sleep(1); continue; }
        nb_sockopts(fd); uint32_t pkey = nb_peer_key(&pa);
        int wait = nb_fail_wait(pkey), slot = -1; char why[64] = "";
        for (int i = 0; i < NB_PEERS && slot < 0; i++) if (!g_nb_pe[i].used) slot = i;
        if (wait > 0) { char a[16]; snprintf(a, sizeof a, "%d", wait); dm_nx_wire(why, sizeof why, DM_NX_WAIT, a, NULL); }
        else if (slot < 0 || nb_open_peers() >= g_nb_max - 1) dm_nx_wire(why, sizeof why, DM_NX_FULL, NULL, NULL);
        if (why[0]) { uint32_t n = 2 + (uint32_t)strlen(why); uint8_t m[80] = {n & 0xff, n >> 8 & 0xff, 0, 0, 0xff, 'X'}; memcpy(m + 6, why, n - 2);
            send(fd, m, 4 + n, MSG_NOSIGNAL); close(fd); char t[200]; dm_nx_text(t, sizeof t, why, 1); nb_log("rechazo una conexión:", t); continue; }
        nb_peer *P = &g_nb_pe[slot];   // plaza libre: el hilo principal ya soltó todo lo de la conexión anterior ('Z')
        P->ip = pkey; P->cid = g_nb_next_cid++; P->joins = 0; P->hs = 0; P->left = 0; P->gid = -1; P->uid = 0; P->name[0] = 0; P->pass_ok = 0;
        P->lvl_wait = 0; P->lv_h = P->lv_t = NULL; P->pick_due = P->pick_last = 0; P->ps_on = 0; P->still = 0; P->ps_lastmove = 0;
        P->fd = fd; __sync_synchronize(); P->used = 1;
        char m[64]; snprintf(m, sizeof m, "(cliente de transporte %u, plaza %d, %d de %d invitados)", P->cid, slot, nb_open_peers(), g_nb_max - 1); nb_log("invitado conectado", m);
        pthread_t t; pthread_create(&t, NULL, nb_rx, P); pthread_detach(t);
    }
}
static void *nb_connect(void *arg) {
#ifdef VX_ONLINE   // destino: código de partida, «IPv4:puerto», «[IPv6]:puerto» o «nombre:puerto» (dm_online.h)
    int bad_said = 0;
    for (int tries = 0; tries < 600; tries++) {   // hasta ~10 min reintentando cada segundo
        struct sockaddr_storage as[4]; socklen_t al[4]; int na = vxo_resolve((const char *)arg, as, al, 4), fd = -1;
        if (!na && !bad_said) { bad_said = 1; nb_log("no entiendo la dirección o el código (sigo intentándolo por si es un nombre que aún no resuelve)", (const char *)arg); }
        for (int i = 0; i < na && fd < 0; i++) fd = vxo_connect_to(&as[i], al[i], 4000);
        if (fd >= 0) {
#else
    char host[128]; snprintf(host, sizeof host, "%s", (const char *)arg); char *c = strrchr(host, ':'); int port = c ? atoi(c + 1) : 4000; if (c) *c = 0;
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port)}; inet_pton(AF_INET, host, &a.sin_addr);
    for (int tries = 0; tries < 600; tries++) {   // hasta ~10 min reintentando cada segundo
        int fd = socket(AF_INET, SOCK_STREAM, 0);
        if (fd >= 0 && !connect(fd, (struct sockaddr *)&a, sizeof a)) {
#endif
            nb_sockopts(fd); g_nb_fd = fd; g_nb_link = 1; nb_log("conectado al anfitrión", (const char *)arg);
            uint8_t h[2 + 1 + 40 + 32 + 16] = {0xff, 'H', NB_PROTO}; strncpy((char *)h + 3, GAME_BUILD_ID_main, 39); strncpy((char *)h + 43, NB_PORT, 31); strncpy((char *)h + 75, NB_PLAT, 15);
            nb_send(h, sizeof h); return nb_rx(NULL); }
        if (fd >= 0) close(fd); sleep(1);
    }
    nb_log("no pude conectar con el anfitrión", (const char *)arg); return NULL;
}
#ifdef VX_ONLINE
// ---- Abrir la partida a Internet (DM_NET_PUBLIC=1, anfitrión): el propio equipo abre el puerto en su router (PCP / NAT-PMP / UPnP) y lo
//      renueva cada 15 min; el código de partida sale en el registro, en un aviso dentro del juego y en DM_HOME/codigo-partida.txt.
//      Sin servidores: nadie más se entera de la partida; el anfitrión pasa el código a quien quiera. Ver docs/ONLINE.md.
//      Open the game to the Internet (host): this device opens its own router port and renews it; the code goes to the log, an in-game
//      notice and DM_HOME/codigo-partida.txt. No servers: nobody else learns about the game; the host shares the code with whoever it wants.
static void nb_online_notice(const char *t) { char *m = strdup(t); if (m && !__sync_bool_compare_and_swap(&g_nb_notice, NULL, m)) free(m); }
static void *nb_online_host(void *arg) {
    int port = (int)(intptr_t)arg, told = 0, fails = 0; vxo_map_t mp; memset(&mp, 0, sizeof mp); char last[120] = "";
    for (;;) {
        vxo_status_t st; int ok = vxo_open(port, &st, &mp);
        char codes[120]; snprintf(codes, sizeof codes, "%s%s%s", st.code4, st.code4[0] && st.code6[0] ? "  " : "", st.code6);
        if (ok && strcmp(codes, last)) {
            snprintf(last, sizeof last, "%s", codes); char m[300];
            snprintf(m, sizeof m, "IPv4 %s (%s)%s%s", st.ok4 ? st.code4 : "-", st.ok4 ? st.how4 : st.why, st.ok6 ? " | IPv6 " : "", st.ok6 ? st.code6 : ""); nb_log("online: código de partida", m);
            const char *h = getenv("DM_HOME"); if (h) { char f[1100]; snprintf(f, sizeof f, "%s/codigo-partida.txt", h); FILE *o = fopen(f, "w");
                if (o) { if (st.ok4) fprintf(o, "%s\n", st.code4); if (st.ok6) fprintf(o, "%s\n", st.code6); fclose(o); } }
            snprintf(m, sizeof m, nb_es() ? "Partida abierta a Internet. Código para tu amigo: %s" : "Game open to the Internet. Code for your friend: %s", st.ok4 ? st.code4 : st.code6);
            nb_online_notice(m); told = 1; fails = 0; }
        else if (!ok) { fails++; nb_log("online: no se pudo abrir la partida a Internet:", st.why);
            if (!told) { char m[300]; snprintf(m, sizeof m, nb_es() ? "Internet: %s. La partida sigue abierta en la red local." : "Internet: %s. The game is still open on the local network.", nb_es() ? st.why : st.why_en);
                nb_online_notice(m); told = 1; } }
        sleep(ok ? VXO_RENEW : fails < 3 ? 60 : 600);
    }
    return NULL;
}
#endif
// ---- Anuncio en la red local (anfitrión): cada segundo un datagrama UDP a la difusión 255.255.255.255:NB_DISC_PORT (y a 127.0.0.1 para pruebas en el mismo equipo)
//      «VXIN|proto|puerto|en_partida|elysium|lleno|personaje|plataforma|versión» (versión = DM_VORTEX_VERSION). Los launchers (Linux y Android) lo escuchan para listar partidas.
//      Preguntar y responder: el anfitrión también escucha en NB_DISC_PORT; a cada pregunta «VXIN?» que llegue contesta con el mismo anuncio
//      DIRECTAMENTE a la IP y puerto de quien preguntó (unicast). La difusión se pierde a ratos en wifi (ahorro de energía, filtros de Android);
//      la respuesta directa no, y llega al momento. Ver docs/MULTIJUGADOR.md. | Query/response: a "VXIN?" query gets the same announce, unicast.
#define NB_DISC_PORT 4001
static pthread_mutex_t g_nb_annlk = PTHREAD_MUTEX_INITIALIZER; static char g_nb_ann_name[17]; static int g_nb_ann_ingame, g_nb_ann_ely, g_nb_port = 4000;
// Intentos fallidos (ver g_nb_fail): segundos que le quedan de espera a esa IP; nb_fail_note apunta un fallo (bad=1) o un acierto
static int nb_fail_wait(uint32_t ip) { int w = 0; pthread_mutex_lock(&g_nb_flk); double now = nb_now();
    for (int i = 0; i < 16; i++) if (g_nb_fail[i].ip == ip && g_nb_fail[i].until > now) w = (int)(g_nb_fail[i].until - now) + 1; pthread_mutex_unlock(&g_nb_flk); return w; }
static int nb_fail_note(uint32_t ip, int bad) {   // devuelve los segundos de espera que empiezan ahora (0 = ninguna)
    pthread_mutex_lock(&g_nb_flk); int k = -1, old = 0; for (int i = 0; i < 16; i++) { if (g_nb_fail[i].ip == ip) { k = i; break; } if (g_nb_fail[i].until < g_nb_fail[old].until) old = i; }
    int w = 0; if (k < 0 && bad) { k = old; g_nb_fail[k].ip = ip; g_nb_fail[k].fails = 0; g_nb_fail[k].until = 0; }
    if (k >= 0) { if (!bad) g_nb_fail[k].fails = 0;
        else if (++g_nb_fail[k].fails >= 3) { int e = g_nb_fail[k].fails - 3; w = e >= 4 ? 60 : 5 << e; g_nb_fail[k].until = nb_now() + w; } }
    pthread_mutex_unlock(&g_nb_flk); return w; }
static double nb_proc_age(void) {   // segundos desde que arrancó este proceso (para medir cuánto tarda el primer anuncio) | seconds since this process started
    FILE *f = fopen("/proc/self/stat", "r"); if (!f) return -1; char buf[1024]; size_t k = fread(buf, 1, sizeof buf - 1, f); fclose(f); buf[k] = 0;
    char *p = strrchr(buf, ')'); if (!p) return -1; unsigned long long st = 0; int fld = 2;   // campo 22 = starttime (tics desde el arranque)
    for (char *q = p + 1; *q && fld < 22; q++) if (*q == ' ') { fld++; if (fld == 22) st = strtoull(q + 1, NULL, 10); }
    struct timespec ts; clock_gettime(CLOCK_BOOTTIME, &ts); long hz = sysconf(_SC_CLK_TCK); return hz > 0 ? ts.tv_sec + ts.tv_nsec / 1e9 - (double)st / hz : -1;
}
// Campos 10-15 (protocolo 4): nombre de la partida | dificultad (-1 eligiendo, 0 normal, 1 pesadilla, 2 infierno) | nivel mínimo (0 = no) |
// jugadores | máximo | con contraseña (0/1). Fields 10-15: game name | difficulty | min level | players | max | password (0/1).
static void nb_ann_msg(char *m, size_t n) {
    pthread_mutex_lock(&g_nb_annlk);
    int players = g_nb_ann_ingame ? 1 + nb_in_peers() : 0, full = nb_open_peers() >= g_nb_max - 1 || players >= g_nb_max;
    snprintf(m, n, "VXIN|%d|%d|%d|%d|%d|%s|%s|%s|%s|%d|%d|%d|%d|%d", NB_PROTO, g_nb_port, g_nb_ann_ingame, g_nb_ann_ely, full, g_nb_ann_name, NB_PLAT, NB_PORT,
             g_nb_gname, g_nb_ann_ingame ? g_nb_diff : -1, g_nb_minlvl, players, g_nb_max, g_nb_pass[0] != 0); pthread_mutex_unlock(&g_nb_annlk);
}
static void *nb_announce(void *arg) {
    (void)arg; int s = socket(AF_INET, SOCK_DGRAM, 0), one = 1; if (s < 0) return NULL; setsockopt(s, SOL_SOCKET, SO_BROADCAST, &one, sizeof one);
    struct sockaddr_in bc = {.sin_family = AF_INET, .sin_port = htons(NB_DISC_PORT), .sin_addr.s_addr = htonl(INADDR_BROADCAST)}, lo = bc; lo.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    // escuchar preguntas en NB_DISC_PORT (compartido con un launcher en el mismo equipo: SO_REUSEADDR); si no se puede, solo se anuncia
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    struct sockaddr_in any = {.sin_family = AF_INET, .sin_port = htons(NB_DISC_PORT), .sin_addr.s_addr = htonl(INADDR_ANY)};
    int qok = !bind(s, (struct sockaddr *)&any, sizeof any); if (!qok) nb_log("anuncio: no puedo escuchar preguntas en el puerto 4001 (solo difusión)", NULL);
    int first = 1; unsigned nq = 0; double tq = nb_now();
    for (;;) { char m[320]; nb_ann_msg(m, sizeof m);
        sendto(s, m, strlen(m), 0, (struct sockaddr *)&bc, sizeof bc); sendto(s, m, strlen(m), 0, (struct sockaddr *)&lo, sizeof lo);
        if (first) { first = 0; char t[64]; snprintf(t, sizeof t, "%.1f s después de arrancar el proceso", nb_proc_age()); nb_log("anuncio: primer envío", t); }
        // 255.255.255.255 solo sale por la interfaz de la ruta por defecto: con Tailscale / ZeroTier / contenedores (podman, distrobox) o
        // datos móviles esa no es la wifi, y los demás no ven la partida. Así que además se envía a la difusión de CADA interfaz IPv4 activa.
        // 255.255.255.255 only leaves through the default-route interface: with Tailscale / ZeroTier / containers or mobile data that is not
        // the Wi-Fi and the others never see the game. So it is also sent to the broadcast address of EVERY active IPv4 interface.
        struct ifaddrs *ifs = NULL;
        if (!getifaddrs(&ifs)) {
            for (struct ifaddrs *i = ifs; i; i = i->ifa_next) {
                if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || !(i->ifa_flags & IFF_UP) || (i->ifa_flags & IFF_LOOPBACK) || !(i->ifa_flags & IFF_BROADCAST)) continue;
                struct sockaddr_in d = bc;
                if (i->ifa_broadaddr && i->ifa_broadaddr->sa_family == AF_INET) d.sin_addr = ((struct sockaddr_in *)i->ifa_broadaddr)->sin_addr;
                else if (i->ifa_netmask) d.sin_addr.s_addr = ((struct sockaddr_in *)i->ifa_addr)->sin_addr.s_addr | ~((struct sockaddr_in *)i->ifa_netmask)->sin_addr.s_addr;
                else continue;
                sendto(s, m, strlen(m), 0, (struct sockaddr *)&d, sizeof d);
            }
            freeifaddrs(ifs);
        }
        // hasta el próximo anuncio (1 s): contestar las preguntas que lleguen | until the next announce: answer incoming queries
        double until = nb_now() + 1.0;
        for (;;) {
            double left = until - nb_now(); if (left <= 0) break;
            if (!qok) { usleep((useconds_t)(left * 1e6)); break; }
            fd_set rs; FD_ZERO(&rs); FD_SET(s, &rs); struct timeval tv = {(time_t)left, (suseconds_t)((left - (time_t)left) * 1e6)};
            if (select(s + 1, &rs, NULL, NULL, &tv) <= 0) continue;
            char q[64]; struct sockaddr_in from; socklen_t fl = sizeof from; ssize_t k = recvfrom(s, q, sizeof q - 1, 0, (struct sockaddr *)&from, &fl);
            if (k < 5 || memcmp(q, "VXIN?", 5)) continue;   // nuestros propios anuncios y los de otros anfitriones también llegan aquí: se ignoran
            nb_ann_msg(m, sizeof m); sendto(s, m, strlen(m), 0, (struct sockaddr *)&from, sizeof from); nq++;
            if (nb_now() - tq >= 30) { char ip[32], t[64]; inet_ntop(AF_INET, &from.sin_addr, ip, sizeof ip); snprintf(t, sizeof t, "%u en 30 s (última de %s)", nq, ip); nb_log("anuncio: preguntas contestadas", t); nq = 0; tq = nb_now(); }
        }
    }
    return NULL;
}
// Vigilante (solo con multijugador): si el bucle del juego no avanza en 10 s, apunta en boot.log en qué está cada hilo
// (/proc/self/task: estado y wchan; D = esperando al núcleo o a la GPU, futex = un cerrojo, sk_stream_wait/wait_woken = un socket).
// Solo registra; no toca nada. Para diagnosticar «se queda colgado» sin SSH.
// Watchdog (multiplayer only): if the game loop does not advance for 10 s, log what every thread is doing (/proc/self/task: state and
// wchan). Logging only; it changes nothing. To diagnose "it hangs" without SSH.
static void nb_dump_threads(void) {
    DIR *d = opendir("/proc/self/task"); if (!d) return; struct dirent *e; char line[200];
    while ((e = readdir(d))) { if (e->d_name[0] == '.') continue; char p[96], comm[32] = "?", wch[64] = "?", st = '?'; FILE *f;
        snprintf(p, sizeof p, "/proc/self/task/%s/comm", e->d_name); if ((f = fopen(p, "r"))) { if (fgets(comm, sizeof comm, f)) comm[strcspn(comm, "\n")] = 0; fclose(f); }
        snprintf(p, sizeof p, "/proc/self/task/%s/wchan", e->d_name); if ((f = fopen(p, "r"))) { if (!fgets(wch, sizeof wch, f)) strcpy(wch, "?"); fclose(f); }
        snprintf(p, sizeof p, "/proc/self/task/%s/stat", e->d_name); if ((f = fopen(p, "r"))) { char b[256]; if (fgets(b, sizeof b, f)) { char *r = strrchr(b, ')'); if (r && r[1]) st = r[2]; } fclose(f); }
        snprintf(line, sizeof line, "  hilo %s %-15s %c %s", e->d_name, comm, st, wch); nb_log("vigilante:", line); }
    closedir(d);
}
static void *nb_watchdog(void *arg) {
    (void)arg; uint64_t last = 0; double since = nb_now(); int told = 0;
    for (;;) { sleep(1); uint64_t fr = *(volatile uint64_t *)&g_np_frames; double now = nb_now();
        if (fr != last) { if (told) { char m[64]; snprintf(m, sizeof m, "%.0f s", now - since); nb_log("vigilante: el bucle del juego vuelve a avanzar tras", m); }
            last = fr; since = now; told = 0; continue; }
        if (!told && fr && now - since >= 10) { told = 1; char m[160];
            if (g_nb_mode == 1) snprintf(m, sizeof m, "desde hace 10 s (fotograma %llu; %d invitados conectados, %d en la partida)", (unsigned long long)fr, nb_open_peers(), nb_in_peers());
            else snprintf(m, sizeof m, "desde hace 10 s (fotograma %llu; conexión %s, saludo %d)", (unsigned long long)fr, g_nb_fd >= 0 ? "abierta" : "cerrada", g_nb_js);
            nb_log("vigilante: el bucle del juego no avanza", m); nb_dump_threads(); } }
    return NULL;
}
static void nb_start(void) {
    const char *h = getenv("DM_NET_HOST"), *j = getenv("DM_NET_JOIN"), *c = getenv("DM_NET_CID"); pthread_t t;
    if (c && atoi(c) > 0) g_nb_next_cid = (uint32_t)atoi(c);   // primer nº de cliente de transporte (pruebas)
    for (int i = 0; i < NB_PEERS; i++) { pthread_mutex_init(&g_nb_pe[i].wlk, NULL); g_nb_pe[i].fd = -1; g_nb_pe[i].gid = -1; }
    if (h && *h) {
        const char *e = getenv("DM_NET_NAME"); if (e) dm_net_clean_name(g_nb_gname, sizeof g_nb_gname, e, DM_NET_NAME_MAX);
        e = getenv("DM_NET_PASS"); if (e) snprintf(g_nb_pass, sizeof g_nb_pass, "%s", e);
        e = getenv("DM_NET_MINLVL"); g_nb_minlvl = e ? atoi(e) : 0; if (g_nb_minlvl < 0 || g_nb_minlvl > 99) g_nb_minlvl = 0;
        e = getenv("DM_NET_MAX"); g_nb_max = e ? atoi(e) : DM_NET_DEFAULT_PLAYERS; if (g_nb_max < 2) g_nb_max = 2; if (g_nb_max > DM_NET_MAX_PLAYERS) g_nb_max = DM_NET_MAX_PLAYERS;
        char m[200]; snprintf(m, sizeof m, "«%s», nivel mínimo %d, máximo %d jugadores, %s", g_nb_gname[0] ? g_nb_gname : "(sin nombre)", g_nb_minlvl, g_nb_max, g_nb_pass[0] ? "con contraseña" : "sin contraseña");
        nb_log("anfitrión: partida", m);
        g_nb_mode = 1; g_nb_port = atoi(h); pthread_create(&t, NULL, nb_listen, (void *)(intptr_t)atoi(h)); pthread_detach(t);
        const char *na = getenv("DM_NET_ANNOUNCE"); if (!na || *na != '0') { pthread_create(&t, NULL, nb_announce, NULL); pthread_detach(t); }
#ifdef VX_ONLINE
        const char *pu = getenv("DM_NET_PUBLIC"); if (pu && *pu == '1') { pthread_create(&t, NULL, nb_online_host, (void *)(intptr_t)atoi(h)); pthread_detach(t); }
#endif
    }
    else if (j && *j) { g_nb_mode = 2; pthread_create(&t, NULL, nb_connect, (void *)j); pthread_detach(t); }
    if (g_nb_mode) { const char *w = getenv("DM_NET_WATCHDOG"); if (!w || *w != '0') { pthread_create(&t, NULL, nb_watchdog, NULL); pthread_detach(t); } }
}
// ---- Guardado del invitado: el servidor del anfitrión serializa a TODOS los jugadores (0x6f3730) y deja cada .d2s en 0x5dd1d0(id, trozo, len, 1);
//      el anfitrión captura el del invitado y se lo manda (marco 0xff 'S' + .d2s); el invitado lo guarda en memoria y lo escribe en su carpeta de trabajo
//      en cada confirmación de guardado (gancho previo [5]), así sustituye al .d2s de su partida local fantasma dentro de la misma confirmación atómica.
static pthread_mutex_t g_nb_svlk = PTHREAD_MUTEX_INITIALIZER;
static char g_nb_guard[17];   // invitado: personaje que está (o estuvo en esta partida) en el mundo del anfitrión: su .d2s local no se confirma nunca
static uint8_t *g_nb_sv; static uint32_t g_nb_svlen; static int g_nb_want_commit; static char g_nb_svname[17]; static uint64_t g_nb_svn;
static uint32_t d2s_sum(uint8_t *d, uint32_t n) { memset(d + 12, 0, 4); uint32_t s = 0; for (uint32_t i = 0; i < n; i++) s = ((s << 1) | (s >> 31)) + d[i]; memcpy(d + 12, &s, 4); return s; }
static void nb_on_save(const uint64_t *r) {
    uint32_t id = (uint32_t)r[0], add = (uint32_t)r[3] & 1; const uint8_t *p = (const uint8_t *)(uintptr_t)r[1]; uint64_t n = r[2];
    char nm[17] = ""; int d2s = p && n >= 0x13b + 16 && !memcmp(p, "\x55\xaa\x55\xaa", 4); if (d2s) { memcpy(nm, p + 0x12b, 16); nm[16] = 0; }
    if (g_np) { pthread_mutex_lock(&g_np_lk); fprintf(g_np, "{\"g\":29,\"w\":\"save_sink\",\"id\":%u,\"len\":%llu,\"add\":%u,\"d2s\":%d,\"name\":\"%s\"}\n", id, (unsigned long long)n, add, d2s, nm); fflush(g_np); pthread_mutex_unlock(&g_np_lk); }
    if (g_nb_mode != 1 || !n) return;
    // id de cliente del juego de cada invitado: por el nombre del personaje cuando el trozo es un .d2s; si no, como antes (el primero que
    // aparece es el anfitrión; uno nuevo es del invitado aceptado que aún no tiene id, si solo hay uno así)
    // game client id of each guest: by character name when the piece is a .d2s; otherwise the first id seen is the host's and a new one
    // belongs to the accepted guest still without an id (if there is exactly one)
    nb_peer *P = NULL;
    if (d2s) { for (int i = 0; i < NB_PEERS && !P; i++) if (g_nb_pe[i].used && g_nb_pe[i].name[0] && !strcmp(g_nb_pe[i].name, nm)) P = &g_nb_pe[i]; }
    else { static int first = -1; if (first < 0) { first = (int)id; g_nb_host_id = (int)id; }
        else if ((int)id != first) { int known = 0, cand = 0; nb_peer *C = NULL;
            for (int i = 0; i < NB_PEERS; i++) if (g_nb_pe[i].used) { if (g_nb_pe[i].gid == (int)id) known = 1; else if (g_nb_pe[i].hs == 2 && !g_nb_pe[i].left && g_nb_pe[i].gid < 0) { cand++; C = &g_nb_pe[i]; } }
            if (!known && cand == 1) P = C; } }
    if (P && P->gid != (int)id) { P->gid = (int)id; char m[48]; snprintf(m, sizeof m, "%u (%s)", id, P->name[0] ? P->name : "?"); nb_log("id de cliente del juego del invitado:", m); }
    if (add && d2s && P && P->gid == (int)id && n < 0xfff0 && P->fd >= 0) {   // solo a quien es ese personaje
        uint8_t *m = malloc(n + 2); if (!m) return; m[0] = 0xff; m[1] = 'S'; memcpy(m + 2, p, n); nb_psend(P, m, (uint32_t)n + 2); free(m);
        nb_log("enviado al invitado su .d2s:", nm);
    }
}
static void nb_got_save(const uint8_t *p, uint32_t n) {
    if (n < 0x13b + 16 || memcmp(p, "\x55\xaa\x55\xaa", 4)) { nb_log("marco de guardado no válido", NULL); return; }
    uint8_t *c = malloc(n); if (!c) return; memcpy(c, p, n); d2s_sum(c, n);
    char nm[17]; memcpy(nm, c + 0x12b, 16); nm[16] = 0; for (char *q = nm; *q; q++) if (*q == '/' || *q == '.') { free(c); nb_log("nombre no válido en el .d2s recibido", NULL); return; }
    pthread_mutex_lock(&g_nb_svlk); free(g_nb_sv); g_nb_sv = c; g_nb_svlen = n; strcpy(g_nb_svname, nm); g_nb_svn++; pthread_mutex_unlock(&g_nb_svlk);
    const char *h = getenv("DM_HOME"); if (h) { char f[1200]; snprintf(f, sizeof f, "%s/net-%s-%llu.d2s", h, nm, (unsigned long long)g_nb_svn); FILE *o = fopen(f, "wb"); if (o) { fwrite(c, 1, n, o); fclose(o); } }
    char m[64]; snprintf(m, sizeof m, "%s (%u bytes)", nm, n); nb_log("recibido .d2s del anfitrión:", m); g_nb_want_commit = 1;
}
static void nb_pre_commit(const char *wd) {
    pthread_mutex_lock(&g_nb_svlk);
    if (g_nb_guard[0] && wd && !(g_nb_sv && !strcmp(g_nb_svname, g_nb_guard))) {   // sin copia del anfitrión: se deshace lo que escribió la partida local (se vuelve a la última confirmada)
        char d[1200], c[1200], t[1220]; size_t L = strlen(wd); snprintf(d, sizeof d, "%s/%s/%s.d2s", wd, g_nb_guard, g_nb_guard);
        snprintf(c, sizeof c, "%.*s/%s/%s.d2s", (int)(L > 5 && !strcmp(wd + L - 5, ".work") ? L - 5 : L), wd, g_nb_guard, g_nb_guard);
        if (strcmp(c, d)) { FILE *i = fopen(c, "rb"), *o = NULL; snprintf(t, sizeof t, "%s.nettmp", d); int ok = 0;
            if (i && (o = fopen(t, "wb"))) { uint8_t buf[8192]; size_t k; ok = 1; while ((k = fread(buf, 1, sizeof buf, i)) > 0) if (fwrite(buf, 1, k, o) != k) ok = 0; }
            if (i) fclose(i); if (o && fclose(o)) ok = 0;
            if (ok && !rename(t, d)) LOG("[netbridge] confirmación de guardado: %s.d2s sin cambios (lo de la partida local no cuenta; aún no hay copia del anfitrión)", g_nb_guard);
            else { remove(t); if (i) LOG("【红】[netbridge] no pude restaurar %s", d); } } }
    if (g_nb_sv && wd) {
        char d[1200], t[1220]; struct stat st; snprintf(d, sizeof d, "%s/%s", wd, g_nb_svname);
        if (!stat(d, &st)) { snprintf(d, sizeof d, "%s/%s/%s.d2s", wd, g_nb_svname, g_nb_svname); snprintf(t, sizeof t, "%s.nettmp", d);
            FILE *o = fopen(t, "wb"); int ok = o && fwrite(g_nb_sv, 1, g_nb_svlen, o) == g_nb_svlen; if (o && fclose(o)) ok = 0;
            if (ok && !rename(t, d)) { LOG("[netbridge] confirmación de guardado: %s.d2s = copia del anfitrión (%u bytes)", g_nb_svname, g_nb_svlen); }
            else { remove(t); LOG("【红】[netbridge] no pude escribir %s", d); } }
        else LOG("【红】[netbridge] el invitado no tiene la carpeta del personaje %s; no escribo", g_nb_svname);
    }
    pthread_mutex_unlock(&g_nb_svlk);
}
__attribute__((constructor)) static void nb_hook_install(void) { extern void (*g_dm_pre_commit_hook[8])(const char *); g_dm_pre_commit_hook[5] = nb_pre_commit; }
static int nb_save_client(uint8_t *b, int id) {   // el servidor guarda a ese jugador (0x5d4980 aborta si el id no existe: se comprueba antes en la tabla de clientes)
    if (id < 0) return 0; uint64_t c = *(volatile uint64_t *)(b + 0x2d6f610 + 8 * (id & 0xff)); int k = 0;
    while (c && k++ < 64 && *(volatile uint32_t *)(uintptr_t)c != (uint32_t)id) c = *(volatile uint64_t *)(uintptr_t)(c + 0x660);
    if (!c || *(volatile uint32_t *)(uintptr_t)c != (uint32_t)id || !*(volatile uint64_t *)(uintptr_t)(c + 0x2e0)) return 0;
    ((void (*)(uint32_t))(b + 0x5d4980))((uint32_t)id); return 1;
}
// ---- saludo: ayudantes (hilo principal) ----
static int nb_my_char(uint8_t *b, char out[17]) {   // personaje del cliente local (mismo método que dm_elysium.c)
    uint64_t pl = ((uint64_t (*)(uint32_t))(b + 0x4609a0))(*(uint32_t *)(b + 0x2d27e4c)), pd = pl ? *(uint64_t *)(pl + 0x10) : 0;
    out[0] = 0; if (pd) { strncpy(out, (const char *)(uintptr_t)pd, 16); out[16] = 0; } return out[0] != 0; }
static int nb_char_ely(const char *name) {   // ¿personaje Elysium? (lista sw_elysium.txt del directorio de partidas; DM_TEST_ELYSIUM=<nombre> para pruebas, como dm_elysium.c)
    const char *te = getenv("DM_TEST_ELYSIUM"); if (te && !strcmp(te, name)) return 1;
    const char *wd = dm_save_workdir(); if (!wd) return 0; char p[1100], l[128]; snprintf(p, sizeof p, "%s/sw_elysium.txt", wd); FILE *f = fopen(p, "r"); if (!f) return 0;
    int on = 0; while (!on && fgets(l, sizeof l, f)) { l[strcspn(l, "\r\n")] = 0; on = !strcmp(l, name); } fclose(f); return on; }
static void nb_refuse(nb_peer *P, int code, const char *a, const char *b) {   // anfitrión: rechazo con motivo (código, ver dm_netproto.h) y corte de esa conexión
    char why[160], t[260]; dm_nx_wire(why, sizeof why, code, a, b); uint32_t n = (uint32_t)strlen(why); uint8_t m[2 + 160] = {0xff, 'X'}; memcpy(m + 2, why, n); nb_psend(P, m, n + 2);
    dm_nx_text(t, sizeof t, why, 1); nb_log("anfitrión: rechazo al invitado:", t); int fd = P ? P->fd : -1; if (fd >= 0) shutdown(fd, SHUT_RDWR); }
static void nb_rand(uint8_t *o, size_t n) {   // reto: /dev/urandom (Linux y Android); si no se puede, reloj y rand | challenge bytes
    int fd = open("/dev/urandom", O_RDONLY); size_t k = 0; if (fd >= 0) { ssize_t r = read(fd, o, n); k = r > 0 ? (size_t)r : 0; close(fd); }
    if (k < n) { srand((unsigned)(nb_now() * 1e6)); for (; k < n; k++) o[k] = (uint8_t)(rand() ^ (int)(nb_now() * 1e9)); } }
static void nb_try_join(void) {   // invitado: en cuanto hay bienvenida y su .d2s tiene el nombre, pide unirse con su modo
    if (g_nb_mode != 2 || g_nb_jsent || g_nb_js != 1 || g_nb_jd2s_n < 0x12b + 16 || memcmp(g_nb_jd2s, "\x55\xaa\x55\xaa", 4)) return;
    char nm[17]; memcpy(nm, g_nb_jd2s + 0x12b, 16); nm[16] = 0; int ely = nb_char_ely(nm);
    uint32_t sd; memcpy(&sd, g_nb_jd2s + NB_D2S_SEED, 4);
    if (g_nb_host_seed && sd != g_nb_host_seed) {   // la subida pasó antes de la bienvenida y no se pudo cambiar: con otro mapa el cliente se cerraría
        g_nb_jsent = 1; const char *why = "#13||";   // DM_NX_MAP
        g_nb_local_x = why; return; }   // se procesa como un rechazo en el bombeo (hilo principal): sigue en solitario con su mapa
    uint8_t j[2 + 1 + 16 + 1] = {0xff, 'J', (uint8_t)ely}; memcpy(j + 3, nm, 16); j[19] = g_nb_jd2s[0x1b]; nb_send(j, sizeof j); g_nb_jsent = 1;   // .d2s +0x1b = nivel
    char m[64]; snprintf(m, sizeof m, "%s (%s, nivel %d)", nm, ely ? "Elysium" : "normal", j[19]); nb_log("invitado: pido unirme con", m); }
static void nb_send_my_pos(uint8_t *b, nb_peer *P);
static void nb_host_possync(uint8_t *b, nb_peer *P, const uint8_t *d, uint32_t n);
static void nb_host_ctl(uint8_t *b, nb_peer *P, const uint8_t *d, uint32_t n, int internal) {   // anfitrión: marcos de control de ese invitado
    if (n >= 2 && d[1] == 'Q') { nb_host_possync(b, P, d, n); return; }   // dónde está el invitado (sincronía de posición)
    if (n >= 2 && d[1] == 'R') { if (P->hs == 2) nb_send_my_pos(b, P); return; }   // el invitado pide mi posición (al dejar su partida local)
    char me[17]; int ingame = *(volatile uint32_t *)(b + NP_SRV + 0x20038) == 1 && nb_my_char(b, me); if (!ingame) me[0] = 0;
    if (d[1] == 'H' && n >= 2 + 1 + 40 + 32 + 16) {
        char build[41], port[33], plat[17], m[160]; memcpy(build, d + 3, 40); build[40] = 0; memcpy(port, d + 43, 32); port[32] = 0; memcpy(plat, d + 75, 16); plat[16] = 0;
        snprintf(m, sizeof m, "protocolo %d, %s, port %s", d[2], plat, port); nb_log("anfitrión: saludo del invitado:", m);
        if (d[2] != NB_PROTO) { char a[8], g[8]; snprintf(a, sizeof a, "%d", NB_PROTO); snprintf(g, sizeof g, "%d", d[2]); nb_refuse(P, DM_NX_PROTO, a, g); return; }
        if (strcmp(build, GAME_BUILD_ID_main)) { nb_refuse(P, DM_NX_BUILD, NULL, NULL); return; }
        if (strcmp(port, NB_PORT)) { nb_refuse(P, DM_NX_PORT, NB_PORT, port); return; }
        P->hs = 1; P->pass_ok = 0; nb_rand(P->nonce, sizeof P->nonce);
        uint8_t w[2 + 3 + 16 + 4 + DM_NET_NONCE + 2] = {0xff, 'W', NB_PROTO, (uint8_t)ingame, (uint8_t)(ingame && dm_elysium_active())}; memcpy(w + 5, me, 16);
        uint32_t sd = ingame ? g_nb_my_seed : 0; memcpy(w + 21, &sd, 4); memcpy(w + 25, P->nonce, DM_NET_NONCE); w[41] = g_nb_pass[0] != 0; w[42] = (uint8_t)g_nb_minlvl;
        nb_psend(P, w, sizeof w); return; }
    if (d[1] == 'K' && n >= 2 + 32) {   // respuesta al reto de la contraseña | password challenge answer
        if (P->hs < 1) { nb_refuse(P, DM_NX_NOHELLO, NULL, NULL); return; }
        uint8_t want[32]; dm_net_pass_answer(g_nb_pass, P->nonce, want);
        if (!g_nb_pass[0] || dm_net_ct_eq(want, d + 2, 32)) { P->pass_ok = 1; nb_fail_note(P->ip, 0); uint8_t k[2] = {0xff, 'k'}; nb_psend(P, k, 2); nb_log("anfitrión: contraseña correcta", NULL); return; }
        int wait = nb_fail_note(P->ip, 1); if (wait > 0) { char a[16]; snprintf(a, sizeof a, "%d", wait); nb_refuse(P, DM_NX_WAIT, a, NULL); } else nb_refuse(P, DM_NX_PASS, NULL, NULL); return; }
    if (d[1] == 'J' && n >= 2 + 1 + 16) {
        char nm[17]; memcpy(nm, d + 3, 16); nm[16] = 0; int ely = d[2] != 0, mine = dm_elysium_active();
        int lvl = n >= 2 + 1 + 16 + 1 ? d[19] : 0;
        if (P->hs < 1) { nb_refuse(P, DM_NX_NOHELLO, NULL, NULL); return; }
        if (!ingame) { nb_refuse(P, DM_NX_NOTINGAME, NULL, NULL); return; }
        if (g_nb_pass[0] && !P->pass_ok) { int wait = nb_fail_note(P->ip, 1); char a[16]; snprintf(a, sizeof a, "%d", wait); nb_refuse(P, wait > 0 ? DM_NX_WAIT : DM_NX_PASS, a, NULL); return; }
        if (ely != mine) { nb_refuse(P, ely ? DM_NX_ELY_GUEST : DM_NX_ELY_HOST, NULL, NULL); return; }
        if (g_nb_minlvl && lvl < g_nb_minlvl) { char a[8], c[8]; snprintf(a, sizeof a, "%d", lvl); snprintf(c, sizeof c, "%d", g_nb_minlvl); nb_refuse(P, DM_NX_LEVEL, a, c); return; }
        for (int i = 0; i < NB_PEERS; i++) { nb_peer *O = &g_nb_pe[i]; if (O != P && O->used && O->hs == 2 && !O->left && !strcmp(O->name, nm)) { nb_refuse(P, DM_NX_NAME, nm, NULL); return; } }
        if (!strcmp(nm, me)) { nb_refuse(P, DM_NX_NAME, nm, NULL); return; }   // dos personajes con el mismo nombre no pueden estar en la misma partida
        P->lvl_wait = g_nb_minlvl > 0; P->lvl_t0 = nb_now(); nb_free_list(&P->lv_h, &P->lv_t);   // con nivel mínimo: se vuelve a mirar en su .d2s
        if (P->joins++) P->cid = g_nb_next_cid++;   // cada entrada con su propio nº de cliente de transporte
        P->hs = 2; P->left = 0; P->gid = -1; P->uid = 0; P->ps_on = 0; P->still = 0; strcpy(P->name, nm); uint8_t a[2] = {0xff, 'A'}; nb_psend(P, a, 2);
        char m[120]; snprintf(m, sizeof m, "%s (%s), cliente de transporte %u, plaza %d; en la partida: %d de %d jugadores", nm, ely ? "Elysium" : "normal", P->cid, (int)(P - g_nb_pe), 1 + nb_in_peers(), g_nb_max); nb_log("anfitrión: invitado aceptado:", m); return; }
    if (d[1] == 'L' && n >= 3 && internal) {   // interno: el invitado se cortó → 0x69 por él
        if (P->lvl_wait) { P->lvl_wait = 0; nb_free_list(&P->lv_h, &P->lv_t); P->left = 1; return; }   // aún no había entrado nada suyo en el servidor
        uint8_t lv = 0x69; uint64_t sp[2] = {(uint64_t)(uintptr_t)&lv, (uint64_t)(uintptr_t)(&lv + 1)};
        ((void (*)(void *, uint32_t, uint64_t *))(b + 0x8418cc))(b + NP_SRV, P->cid, sp); P->left = 1; return; }
    if (d[1] == 'Z' && internal) {   // interno: conexión cerrada, lo último que llega de ella → se suelta la plaza
        nb_free_list(&P->lv_h, &P->lv_t); P->lvl_wait = 0; P->hs = 0; P->ps_on = 0; P->pick_due = 0; P->gid = -1; P->fd = -1;
        char m[64]; snprintf(m, sizeof m, "%d (%s)", (int)(P - g_nb_pe), P->name[0] ? P->name : "sin personaje"); P->name[0] = 0;
        __sync_synchronize(); P->used = 0; nb_log("anfitrión: plaza libre", m); return; }
}
static void nb_join_ctl(uint8_t *b, const uint8_t *d, uint32_t n) {   // invitado: marcos de control del anfitrión
    if (d[1] == 'W' && n >= 2 + 3 + 16 + 4) { char hn[17], m[96]; memcpy(hn, d + 5, 16); hn[16] = 0; g_nb_host_ely = d[4]; memcpy(&g_nb_host_seed, d + 21, 4); g_nb_js = 1;
        if (n >= 2 + 3 + 16 + 4 + DM_NET_NONCE + 2 && d[41]) {   // partida con contraseña: respuesta al reto con la que puso el jugador (DM_NET_PASS) | password game
            const char *pw = getenv("DM_NET_PASS"); uint8_t k[2 + 32] = {0xff, 'K'}; dm_net_pass_answer(pw ? pw : "", d + 25, k + 2); nb_send(k, sizeof k);
            nb_log("invitado: la partida tiene contraseña; mando la respuesta al reto", pw && *pw ? NULL : "(no tengo contraseña: DM_NET_PASS vacía)"); }
        snprintf(m, sizeof m, "%s, %s%s", hn[0] ? hn : "(sin personaje)", d[3] ? "" : "aún no está en partida, ", d[4] ? "partida Elysium" : "partida normal"); nb_log("invitado: bienvenida del anfitrión:", m); nb_try_join(); return; }
    if (d[1] == 'A') { g_nb_js = 3; pthread_mutex_lock(&g_nb_svlk); memcpy(g_nb_guard, g_nb_jd2s + 0x12b, 16); g_nb_guard[16] = 0; pthread_mutex_unlock(&g_nb_svlk); int k = 0; for (np_frame *f = g_nb_hold_h; f; f = f->next, k++) nb_send(f->data, f->len);
        nb_free_list(&g_nb_hold_h, &g_nb_hold_t); nb_free_list(&g_nb_loc_h, &g_nb_loc_t); char m[48]; snprintf(m, sizeof m, "(%d paquetes retenidos enviados)", k); nb_log("invitado: aceptado en la partida", m); return; }
    if (d[1] == 'k') { nb_log("invitado: contraseña aceptada", NULL); return; }
    if (d[1] == 'X') { if (g_nb_js == 4) return; char raw[200], why[260], wl[260]; uint32_t k = n - 2 < sizeof raw - 1 ? n - 2 : sizeof raw - 1; memcpy(raw, d + 2, k); raw[k] = 0;
        dm_nx_text(why, sizeof why, raw, nb_es()); dm_nx_text(wl, sizeof wl, raw, 1); int was = g_nb_js; g_nb_js = 4; g_nb_link = 0; nb_log("invitado: el anfitrión me rechaza:", wl);
        if (was == 3 && *(volatile uint32_t *)(b + NP_CONN + 0x14) == 1) { g_nb_exit_req = 1; g_nb_notice = strdup(nb_es() ? "Multijugador: se perdió la conexión con el anfitrión. Guardando y saliendo." : "Multiplayer: the connection to the host was lost. Saving and leaving.");
            nb_log("invitado: estaba en el mundo del anfitrión; guardo y salgo", NULL); int fd = g_nb_fd; if (fd >= 0) shutdown(fd, SHUT_RDWR); return; }
        int rep = 0; if (*(volatile uint32_t *)(b + NP_CONN + 0x14) == 1) for (np_frame *f = g_nb_loc_h; f; f = f->next, rep++) { uint64_t pl[2] = {(uint64_t)(uintptr_t)f->data, f->len}; ((void (*)(void *, uint64_t *))(b + 0x8415e4))(b + NP_CONN, pl); }
        nb_free_list(&g_nb_loc_h, &g_nb_loc_t); nb_free_list(&g_nb_hold_h, &g_nb_hold_t);
        char t[320]; snprintf(t, sizeof t, nb_es() ? "Multijugador: %s. Sigues jugando solo." : "Multiplayer: %s. You keep playing alone.", why); g_nb_notice = strdup(t);
        char m[48]; snprintf(m, sizeof m, "(%d paquetes del servidor local reinyectados)", rep); nb_log("invitado: sigo en solitario", m);
        int fd = g_nb_fd; if (fd >= 0) shutdown(fd, SHUT_RDWR); return; }
}
// Hilo principal del juego, cada fotograma: entrega lo que llegó por la red
// Partida local del invitado. El invitado tiene su propia partida local (de ahí sale su cliente) y en ella su personaje es la unidad de
// jugador 1, el mismo id que el anfitrión en la suya. En partida local el cliente no usa paquetes para las unidades que existen en su
// servidor local: las copia de él. Así que la unidad 1 del cliente del invitado (el ANFITRIÓN, en la partida de verdad) se quedaba
// clavada donde apareció o seguía al invitado paso a paso, y no hacía caso de nada de lo que mandaba el anfitrión: el invitado lo veía
// siempre encima (medido con DM_NET_DBG: la unidad 1 del cliente = la unidad 1 del servidor local). Arreglo: una vez aceptado, las
// órdenes del invitado ya no entran en su servidor local (nb_on_c2s) y, 2 s después, su jugador sale de esa partida con la misma orden
// que usa el juego (0x69). Luego pide al anfitrión su posición ('R'), porque lo que llegó antes no se aplicó. DM_NET_GHOST=0 lo quita.
// Guest's local game: its player is unit 1 there, same id as the host's player; a local-game client copies units that exist in its local
// server instead of applying packets, so the guest saw the host stuck on top of itself. Once accepted, the guest's player leaves the
// local game (0x69) and asks the host for its position.
static void nb_ghost_leave(uint8_t *b) {
    static int done; static double t0; if (g_nb_js != 3) { done = 0; t0 = 0; g_nb_ghost_done = 0; } if (done || g_nb_mode != 2 || g_nb_js != 3) return;
    { const char *e = getenv("DM_NET_GHOST"); if (e && *e == '0') { done = 1; return; } }
    double now = nb_now(); if (!t0) { t0 = now; return; } if (now - t0 < 2.0) return; done = 1;
    uint8_t lv = 0x69; uint64_t span[2] = {(uint64_t)(uintptr_t)&lv, (uint64_t)(uintptr_t)(&lv + 1)};
    g_nb_ghost_pass = 1; ((void (*)(void *, uint32_t, uint64_t *))(b + 0x8418cc))(b + NP_SRV, 0, span); g_nb_ghost_pass = 0;
    nb_log("invitado: mi jugador sale de la partida local (0x69); desde ahora solo cuenta la del anfitrión", NULL); g_nb_ghost_done = 1;
    uint8_t rq[2] = {0xff, 'R'}; nb_send(rq, 2);   // y pide al anfitrión dónde están los demás (lo que llegó antes lo tapaba la partida local)
}
// Anfitrión, al recibir 'R': manda al invitado la posición actual de su jugador como 0x15 (recolocar), igual que el servidor.
static void nb_send_my_pos(uint8_t *b, nb_peer *P) {
    uint32_t slot = *(uint32_t *)(uintptr_t)(b + 0x2d27e4c); if (slot >= 8) return; uint32_t id = *(uint32_t *)(uintptr_t)(b + 0x2d67380 + 4 * slot);
    uint64_t u = *(uint64_t *)(uintptr_t)(b + 0x2d673a0 + 8 * (id & 0x7f)); while (u && *(uint32_t *)(uintptr_t)(u + 8) != id) u = *(uint64_t *)(uintptr_t)(u + 0x158);
    uint64_t pp = u ? *(uint64_t *)(uintptr_t)(u + 0x38) : 0; if (!pp) return; uint16_t c[4]; memcpy(c, (void *)(uintptr_t)pp, 8);
    uint8_t m[11] = {0x15, 0}; memcpy(m + 2, &id, 4); memcpy(m + 6, &c[1], 2); memcpy(m + 8, &c[3], 2); m[10] = 1; nb_psend(P, m, sizeof m);
    char t[64]; snprintf(t, sizeof t, "id %u en (%x,%x) → %s", id, c[1], c[3], P->name); nb_log("anfitrión: le paso al invitado mi posición", t);
}
static uint64_t nb_game_client(uint8_t *b, int id) { if (!b || id < 0) return 0; uint64_t c = *(volatile uint64_t *)(b + 0x2d6f610 + 8 * (id & 0xff)); int k = 0;
    while (c && k++ < 64 && *(volatile uint32_t *)(uintptr_t)c != (uint32_t)id) c = *(volatile uint64_t *)(uintptr_t)(c + 0x660); return c && *(volatile uint32_t *)(uintptr_t)c == (uint32_t)id ? c : 0; }
// Parada del invitado. Con el stick, el servidor lleva la unidad hacia un destino adelantado (ruta +0x10, copia en +0xc8, ~10 casillas
// por delante) que el cliente renueva a cada paso con 0x42. El jugador local del anfitrión para porque el servidor lee su stick directamente
// (partida local), pero el invitado solo manda al soltar un 0x03 «ve a donde estoy», que el servidor no aplica porque su unidad ya está
// ahí: seguía corriendo ~1,3 s hasta el destino adelantado y el anfitrión lo veía 10 casillas más allá de donde el invitado se había
// parado (medido en el servidor del anfitrión, posición a cada vuelta). Al llegar esa parada, el destino pasa a ser el punto donde se paró el invitado.
// Guest stop: the server keeps running the guest's unit to the stick look-ahead target; on the guest's stop packet, set that target to
// the point where the guest stopped.
static void nb_ps_arm(nb_peer *P, uint32_t id, uint16_t x, uint16_t y, double secs);
static uint64_t nb_srv_unit(uint8_t *b, nb_peer *P, uint32_t id);
static void nb_guest_stop(uint8_t *b, nb_peer *P, const uint8_t *xy) {
    static int on = -1; if (on < 0) { const char *e = getenv("DM_NET_STOPFIX"); on = !e || *e != '0'; } if (!on) return;
    uint64_t gc = nb_game_client(b, P->gid >= 0 ? P->gid : g_nb_host_id), G = gc ? *(uint64_t *)(uintptr_t)(gc + 0x2e0) : 0; if (!G) return;
    // la unidad de ESTE invitado: la suya si ya la dijo en 'Q'; si no, la de jugador (id ≥ 8: el anfitrión tiene 1–7) más cerca del punto
    // que no sea de otro invitado | this guest's unit: its own id from 'Q' if known; else the nearest player unit (id >= 8) not owned by another guest
    uint16_t sx, sy; memcpy(&sx, xy, 2); memcpy(&sy, xy + 2, 2); uint64_t best = 0; int bd = 1 << 30;
    if (P->uid) { uint64_t u = nb_srv_unit(b, P, P->uid), pp = u ? *(uint64_t *)(uintptr_t)(u + 0x38) : 0;
        if (pp) { uint16_t c[4]; memcpy(c, (void *)(uintptr_t)pp, 8); best = u; bd = abs((int)c[1] - sx) + abs((int)c[3] - sy); } }
    else for (int bk = 0; bk < 128; bk++) for (uint64_t u = *(uint64_t *)(uintptr_t)(G + 0x2230 + 8 * bk); u; u = *(uint64_t *)(uintptr_t)(u + 0x158)) {
        uint32_t id = *(uint32_t *)(uintptr_t)(u + 8), md = *(uint32_t *)(uintptr_t)(u + 0xc); uint64_t pp = *(uint64_t *)(uintptr_t)(u + 0x38); if (id < 8 || !md || !pp) continue;
        int other = 0; for (int i = 0; i < NB_PEERS; i++) if (&g_nb_pe[i] != P && g_nb_pe[i].used && g_nb_pe[i].uid == id) other = 1; if (other) continue;
        uint16_t c[4]; memcpy(c, (void *)(uintptr_t)pp, 8); int d = abs((int)c[1] - sx) + abs((int)c[3] - sy); if (d < bd) { bd = d; best = u; } }
    if (!best || bd > 6) return;   // no es una parada tras andar con el stick
    uint64_t pp = *(uint64_t *)(uintptr_t)(best + 0x38); uint8_t *Pt = (uint8_t *)(uintptr_t)pp;
    uint16_t tx, ty; memcpy(&tx, Pt + 0x10, 2); memcpy(&ty, Pt + 0x12, 2);
    nb_ps_arm(P, *(uint32_t *)(uintptr_t)(best + 8), sx, sy, 2.0);   // y se vigila en cada vuelta (nb_ps_enforce): el servidor vuelve a alargar el destino
    if (tx == sx && ty == sy) return;   // ya iba ahí (una orden de correr normal)
    memcpy(Pt + 0x10, xy, 4); memcpy(Pt + 0xc8, xy, 4);
}
// ---- Sincronía de posición del invitado (DM_NET_POSSYNC=0 la quita, en cualquiera de los dos lados) ----
// Con latencia alta (medido con 350 ± 150 ms simulados), al pararse el invitado la copia de su unidad en el servidor del anfitrión seguía
// corriendo hasta ~10 casillas más allá y se quedaba allí: el anfitrión lo veía en otro sitio, y el servidor llegaba a devolver al
// invitado hacia esa copia. Ahora el invitado manda cada 150 ms dónde está (marco de control 0xff 'Q': u32 id de su unidad, u16 x,
// u16 y, u8 1 = moviéndose) y, si lleva dos avisos quieto y la copia del servidor está a más de 1 casilla y todavía corriendo hacia otro
// sitio, el anfitrión le cambia el destino al punto donde está el invitado (como nb_guest_stop, pero sin límite de distancia y repetido con
// cada aviso). Una copia ya parada no se mueve así (el servidor no hace caso del destino ni de un 0x03 inyectado; probado): solo se apunta.
// Mientras el invitado anda no se corrige nada (ahí la diferencia es solo la latencia). Un anfitrión sin esto ignora 'Q' (no cambia el protocolo).
// Guest position sync: the guest reports its position every 150 ms (0xff 'Q'); when it has been still for two reports and the server's
// copy of its unit is more than 1 tile away and still running elsewhere, the host retargets it to the guest's point. A copy that has
// already stopped cannot be moved this way (tested): it is only logged. A host without this ignores 'Q'.
static int nb_possync_on(void) { static int on = -1; if (on < 0) { const char *e = getenv("DM_NET_POSSYNC"); on = !e || *e != '0'; } return on; }
static int nb_my_client_pos(uint8_t *b, uint32_t *id, uint16_t *x, uint16_t *y) {   // mi jugador en mi cliente (como nb_send_my_pos)
    uint32_t slot = *(volatile uint32_t *)(uintptr_t)(b + 0x2d27e4c); if (slot >= 8) return 0; uint32_t i = *(volatile uint32_t *)(uintptr_t)(b + 0x2d67380 + 4 * slot);
    uint64_t u = *(volatile uint64_t *)(uintptr_t)(b + 0x2d673a0 + 8 * (i & 0x7f)); int k = 0;
    while (u && k++ < 64 && *(volatile uint32_t *)(uintptr_t)(u + 8) != i) u = *(volatile uint64_t *)(uintptr_t)(u + 0x158);
    uint64_t pp = u ? *(volatile uint64_t *)(uintptr_t)(u + 0x38) : 0; if (!pp) return 0; uint16_t c[4]; memcpy(c, (void *)(uintptr_t)pp, 8);
    if (!c[1] && !c[3]) return 0; *id = i; *x = c[1]; *y = c[3]; return 1;
}
static void nb_guest_report(uint8_t *b) {
    static double last; static uint16_t px, py; if (g_nb_mode != 2 || g_nb_js != 3 || !g_nb_ghost_done || g_nb_fd < 0 || !nb_possync_on()) return;
    if (*(volatile uint32_t *)(b + NP_CONN + 0x14) != 1) return;
    double now = nb_now(); if (now - last < 0.15) return; last = now;
    uint32_t id; uint16_t x, y; if (!nb_my_client_pos(b, &id, &x, &y)) return;
    uint8_t m[2 + 4 + 2 + 2 + 1] = {0xff, 'Q'}; memcpy(m + 2, &id, 4); memcpy(m + 6, &x, 2); memcpy(m + 8, &y, 2); m[10] = (x != px || y != py); px = x; py = y;
    nb_send(m, sizeof m);
}
// Corrección en cada fotograma (3 dic, segunda versión). Antes solo se corregía con dos avisos 'Q' seguidos de «quieto» (≥ 300 ms) y una
// copia ya parada no se tocaba. Medido sin latencia: tras el 0x03 de la parada el servidor vuelve a alargar el destino (~10 casillas, la
// orden del stick sigue viva) ~0,1 s después y la copia pasaba 3 casillas y volvía; y a veces la copia acababa parada a 2–3 casillas del
// invitado para siempre. Ahora la parada (0x03 con origen = destino) o el «quieto» de 'Q' dejan ARMADO el punto del invitado: en cada
// vuelta del bucle, mientras la copia corre hacia otro sitio se le pone ese destino, y si está parada lejos (> 1 casilla) se le inyecta,
// en nombre del invitado, un 0x42 (paso de stick: s16 ángulo, u16 x, u16 y = su propia casilla) hacia el punto, que la pone en marcha, y
// el destino se lo pone la vuelta siguiente. 0x42: ángulo en 1/1024 de vuelta, dirección de avance = ángulo + 180° (medido en los
// registros: 0xfd80 → (+1,−1), 0xfe7f → (+1,+1), 0xff80 → (−1,+1)). Se desarma en cuanto el invitado vuelve a andar (0x42, 0x03 a otro
// punto, 'Q' moviéndose) o cuando la copia está en su casilla y parada.
// Per-frame correction: a stop (0x03 from == to) or a still 'Q' arms the guest's point; every loop turn a running copy is retargeted to
// it and a stopped copy > 1 tile away gets an injected 0x42 stick step towards it. Disarmed when the guest moves again.
static void nb_ps_arm(nb_peer *P, uint32_t id, uint16_t x, uint16_t y, double secs) {
    double now = nb_now(); if (!P->ps_on || P->ps_x != x || P->ps_y != y) { P->ps_nkick = 0; P->ps_kick = 0; }
    P->ps_on = 1; P->ps_id = id; P->ps_x = x; P->ps_y = y; if (now + secs > P->ps_until) P->ps_until = now + secs; }
static void nb_ps_disarm(nb_peer *P) { P->ps_on = 0; }
static uint64_t nb_srv_unit(uint8_t *b, nb_peer *P, uint32_t id) {
    uint64_t gc = nb_game_client(b, P->gid >= 0 ? P->gid : g_nb_host_id), G = gc ? *(volatile uint64_t *)(uintptr_t)(gc + 0x2e0) : 0; if (!G) return 0;
    uint64_t u = *(volatile uint64_t *)(uintptr_t)(G + 0x2230 + 8 * (id & 0x7f)); int k = 0;
    while (u && k++ < 64 && *(volatile uint32_t *)(uintptr_t)(u + 8) != id) u = *(volatile uint64_t *)(uintptr_t)(u + 0x158);
    return u; }
static void nb_ps_enforce(uint8_t *b, nb_peer *P) {
    if (!P->ps_on || g_nb_mode != 1 || !P->used || P->hs != 2 || P->left || !nb_possync_on()) { P->ps_on = 0; return; }
    double now = nb_now(); if (now > P->ps_until) { P->ps_on = 0; return; }
    uint64_t u = nb_srv_unit(b, P, P->ps_id), pp = u ? *(volatile uint64_t *)(uintptr_t)(u + 0x38) : 0; if (!pp) return;
    uint8_t *Pt = (uint8_t *)(uintptr_t)pp; uint16_t c[4], t[2]; memcpy(c, Pt, 8); memcpy(t, Pt + 0x10, 4);
    int dx = (int)P->ps_x - c[1], dy = (int)P->ps_y - c[3], ad = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
    if (ad > 60) { P->ps_on = 0; return; }   // lejos de verdad (otra zona, portal): no es cosa de la latencia
    int moving = (t[0] || t[1]) && !(t[0] == c[1] && t[1] == c[3]); char m[220];
    if (moving) {
        if (t[0] != P->ps_x || t[1] != P->ps_y) { memcpy(Pt + 0x10, &P->ps_x, 2); memcpy(Pt + 0x12, &P->ps_y, 2); memcpy(Pt + 0xc8, &P->ps_x, 2); memcpy(Pt + 0xca, &P->ps_y, 2);
            if (++P->ps_nfix <= 40 || P->ps_nfix % 50 == 0) { snprintf(m, sizeof m, "%s: la copia iba hacia (%u,%u) desde (%u,%u); el invitado está en (%u,%u): la llevo allí (%u)", P->name, t[0], t[1], c[1], c[3], P->ps_x, P->ps_y, P->ps_nfix); nb_log("sincronía:", m); } }
        return; }
    if (ad <= 1) { if (!dx && !dy) P->ps_on = 0; return; }   // parada en su casilla (o al lado: dos jugadores no comparten casilla)
    if (now - P->ps_kick < 0.4 || P->ps_nkick >= 6) return;   // la copia parada lejos: un paso de stick hacia el punto (como mucho 6 por parada)
    P->ps_kick = now; P->ps_nkick++;
    double ang = atan2((double)dy, (double)dx) * 180.0 / M_PI - 180.0; while (ang >= 0) ang -= 360; while (ang < -360) ang += 360;
    int16_t v = (int16_t)lround(ang * 1024.0 / 360.0); if (v <= -1024) v += 1024;
    uint8_t k[7] = {0x42, (uint8_t)(v & 0xff), (uint8_t)((uint16_t)v >> 8)}; memcpy(k + 3, &c[1], 2); memcpy(k + 5, &c[3], 2);
    uint64_t span[2] = {(uint64_t)(uintptr_t)k, (uint64_t)(uintptr_t)(k + 7)}; ((void (*)(void *, uint32_t, uint64_t *))(b + 0x8418cc))(b + NP_SRV, P->cid, span);
    snprintf(m, sizeof m, "%s: copia parada en (%u,%u), el invitado en (%u,%u): la pongo en marcha hacia él (0x42 %02x%02x, %u)", P->name, c[1], c[3], P->ps_x, P->ps_y, k[1], k[2], P->ps_nkick); nb_log("sincronía:", m);
}
static void nb_host_possync(uint8_t *b, nb_peer *P, const uint8_t *d, uint32_t n) {   // anfitrión, al recibir 'Q' de ese invitado
    (void)b;
    if (n < 11 || P->hs != 2 || P->left || !nb_possync_on()) return;
    uint32_t id; uint16_t x, y; memcpy(&id, d + 2, 4); memcpy(&x, d + 6, 2); memcpy(&y, d + 8, 2); if (id < 8) return;
    P->uid = id;   // su unidad en el servidor (mismo id en su cliente)
    if (d[10]) { P->still = 0; if (!(P->ps_on && x == P->ps_x && y == P->ps_y)) nb_ps_disarm(P); return; }   // el primer aviso tras parar aún dice «moviéndose»
    if (++P->still < 2) return;
    if (nb_now() - P->ps_lastmove < 0.3) return;   // el 'Q' «quieto» puede salir justo después del primer 0x42 (la casilla aún no ha cambiado)
    nb_ps_arm(P, id, x, y, 0.6);   // se renueva con cada aviso mientras siga quieto
}
// DM_NET_DBG=1: cada 200 ms, posición (con fracción de casilla) de las unidades de jugador en el cliente propio y, en el anfitrión, en su
// servidor. Con «t=» del reloj monótono: con las dos copias en la misma máquina las líneas de los dos registros se comparan directamente.
// DM_NET_DBG=1: every 200 ms, positions (with sub-tile fraction) of the player units in the own client and, on the host, in its server.
static int nb_pos_list(char *o, size_t n, uint64_t hash) {
    int k = 0; size_t w = 0; o[0] = 0;
    for (int bk = 0; bk < 128; bk++) for (uint64_t u = *(volatile uint64_t *)(uintptr_t)(hash + 8 * bk); u && k < 8; u = *(volatile uint64_t *)(uintptr_t)(u + 0x158)) {
        uint32_t id = *(volatile uint32_t *)(uintptr_t)(u + 8); uint64_t pp = *(volatile uint64_t *)(uintptr_t)(u + 0x38); if (!pp) continue;
        uint16_t c[4]; memcpy(c, (void *)(uintptr_t)pp, 8); uint16_t t[2]; memcpy(t, (void *)(uintptr_t)(pp + 0x10), 4);
        int r = snprintf(o + w, n - w, "%s%u=(%.2f,%.2f→%u,%u)", k ? " " : "", id, c[1] + c[0] / 65536.0, c[3] + c[2] / 65536.0, t[0], t[1]);
        if (r < 0 || (size_t)r >= n - w) break; w += (size_t)r; k++; }
    return k;
}
static void nb_dbg_pos(uint8_t *b) {
    static int on = -1; static double last; if (on < 0) { const char *e = getenv("DM_NET_DBG"); on = e && *e == '1'; } if (!on) return;
    double now = nb_now(); if (now - last < 0.2) return; last = now;
    if (*(volatile uint32_t *)(b + NP_CONN + 0x14) != 1) return;   // fuera de partida
    char cl[400], sv[400] = ""; nb_pos_list(cl, sizeof cl, (uint64_t)(uintptr_t)(b + 0x2d673a0));
    if (g_nb_mode == 1) { uint64_t gc = nb_game_client(b, g_nb_host_id), G = gc ? *(volatile uint64_t *)(uintptr_t)(gc + 0x2e0) : 0; if (G) nb_pos_list(sv, sizeof sv, G + 0x2230); }
    char m[900]; snprintf(m, sizeof m, "t=%.2f cli %s%s%s", now, cl, sv[0] ? " | srv " : "", sv); nb_log("pos:", m);
}
// DM_NET_DBG=1, anfitrión: busca en la partida del servidor (G) los contadores que suben en 1 al entrar el invitado y bajan al salir
// (el número de jugadores, del que dependen la vida de los monstruos y la experiencia, «jugadores X»). Copia G antes de entrar, 8 s
// después y 4 s después de salir, y escribe los candidatos. Solo para medir.
// DM_NET_DBG=1, host: finds the counters in the server game G that go up by 1 when the guest joins and back when it leaves.
#define NB_GSNAP 0x3000
static void nb_dbg_players(uint8_t *b) {
    static int on = -1, st; static double t1; static uint32_t A[NB_GSNAP / 4], B[NB_GSNAP / 4], C[NB_GSNAP / 4]; static double last;
    if (on < 0) { const char *e = getenv("DM_NET_DBG"); on = e && *e == '1'; } if (!on || g_nb_mode != 1) return;
    uint64_t gc = nb_game_client(b, g_nb_host_id), G = gc ? *(volatile uint64_t *)(uintptr_t)(gc + 0x2e0) : 0; if (!G) return;
    double now = nb_now(); char m[900];
    if (st == 0) { if (!nb_in_peers()) { if (now - last > 1) { last = now; memcpy(A, (void *)(uintptr_t)G, NB_GSNAP); } } else { st = 1; t1 = now; } return; }
    if (st == 1) { if (now - t1 < 8) return; memcpy(B, (void *)(uintptr_t)G, NB_GSNAP); st = 2;
        size_t w = 0; int k = 0; m[0] = 0; for (int i = 0; i < NB_GSNAP / 4 && k < 40; i++) if (A[i] < 16 && B[i] == A[i] + 1) { w += (size_t)snprintf(m + w, sizeof m - w, " +%#x:%u→%u", i * 4, A[i], B[i]); k++; if (w >= sizeof m - 24) break; }
        nb_log("jugadores: en G sube en 1 al entrar:", m); return; }
    if (st == 2) { if (nb_in_peers()) return; st = 3; t1 = now; return; }
    if (st == 3) { if (now - t1 < 4) return; memcpy(C, (void *)(uintptr_t)G, NB_GSNAP); st = 4;
        size_t w = 0; int k = 0; m[0] = 0; for (int i = 0; i < NB_GSNAP / 4 && k < 40; i++) if (A[i] < 16 && B[i] == A[i] + 1 && C[i] == A[i]) { w += (size_t)snprintf(m + w, sizeof m - w, " +%#x:%u→%u→%u", i * 4, A[i], B[i], C[i]); k++; if (w >= sizeof m - 24) break; }
        nb_log("jugadores: en G sube al entrar y vuelve al salir:", m); }
}
static void nb_pump(uint8_t *b) {
    if (!g_nb_mode) return;
    nb_dbg_pos(b); nb_dbg_players(b); nb_guest_report(b); if (g_nb_mode == 1) for (int i = 0; i < NB_PEERS; i++) if (g_nb_pe[i].used) nb_ps_enforce(b, &g_nb_pe[i]);
    if (g_nb_sb_on && (g_nb_sb_ready || nb_now() - g_nb_sb_t0 > 3.0)) nb_seed_release(b);   // subida completa (o 3 s sin completarse: sigue sin cambiar)
    if (g_nb_local_x) { const char *why = g_nb_local_x; g_nb_local_x = NULL; uint32_t k = (uint32_t)strlen(why); uint8_t x[2 + 160] = {0xff, 'X'}; if (k > 160) k = 160;
        memcpy(x + 2, why, k); nb_join_ctl(b, x, 2 + k); }
    nb_ghost_leave(b);
    // prueba: DM_NET_TEST_DELAY_MS=<ms>[:<variación ms>] retrasa la entrega de lo recibido (simula la latencia de una wifi; el ping no la incluye)
    // test: DM_NET_TEST_DELAY_MS=<ms>[:<jitter ms>] delays delivery of what was received (simulates Wi-Fi latency; the ping does not include it)
    static double dly = -1, jit; if (dly < 0) { const char *e = getenv("DM_NET_TEST_DELAY_MS"); dly = e ? atof(e) / 1000 : 0; const char *c = e ? strchr(e, ':') : NULL; jit = c ? atof(c + 1) / 1000 : 0;
        if (e) { char m[64]; snprintf(m, sizeof m, "%.0f ms ± %.0f ms", dly * 1000, jit * 1000); nb_log("prueba: retardo artificial de entrada", m); } }
    np_frame *f; pthread_mutex_lock(&g_nb_qlk);
    if (dly > 0) {   // solo los que ya «han llegado»; el resto se queda en cola, en orden
        static double due; double now = nb_now(); np_frame *h = g_nb_qh, *last = NULL;
        if (!due && h) due = h->at + dly + jit * ((double)rand() / RAND_MAX);
        for (np_frame *x = h; x && x->at + dly <= now && due <= now; x = x->next) { last = x; due = x->next ? x->next->at + dly + jit * ((double)rand() / RAND_MAX) : 0; if (due < now) due = now; }
        if (last) { f = h; g_nb_qh = last->next; if (!g_nb_qh) g_nb_qt = NULL; last->next = NULL; } else f = NULL;
    } else { f = g_nb_qh; g_nb_qh = g_nb_qt = NULL; }
    pthread_mutex_unlock(&g_nb_qlk);
    {   // medidas cada 5 s: ping y cola (cuántos marcos de red se entregan por vuelta del bucle; se vacía entera en cada vuelta)
        // stats every 5 s: ping and queue (network frames delivered per game-loop turn; the queue is drained whole every turn)
        static double t5, tping; static unsigned qmax, qsum, turns, busy; unsigned qn = 0; for (np_frame *x = f; x; x = x->next) qn++;
        if (qn > qmax) qmax = qn; qsum += qn; turns++; if (qn) busy++;
        double now = nb_now(); int linked = 0;
        if (g_nb_mode == 1) { for (int i = 0; i < NB_PEERS; i++) if (g_nb_pe[i].used && g_nb_pe[i].fd >= 0 && g_nb_pe[i].hs >= 1) linked++; }
        else linked = g_nb_fd >= 0 && g_nb_link;
        if (linked && now - tping >= 1.0) { tping = now;   // anfitrión: a cada invitado (las medidas salen juntas)
            if (g_nb_mode == 1) { for (int i = 0; i < NB_PEERS; i++) if (g_nb_pe[i].used && g_nb_pe[i].fd >= 0 && g_nb_pe[i].hs >= 1) nb_ping_send(&g_nb_pe[i], 0, (uint64_t)(now * 1e9)); }
            else nb_ping_send(NULL, 0, (uint64_t)(now * 1e9)); }
        if (!t5) t5 = now;
        else if (now - t5 >= 5.0) {
            if (linked) { char m[200]; pthread_mutex_lock(&g_nb_stlk);
                if (g_nb_rtt_n) snprintf(m, sizeof m, "ping %.1f / %.1f / %.1f ms (mín/media/máx, %d); cola %u máx, %.2f media por vuelta, %u de %u vueltas con datos (%.0f vueltas/s)",
                                         g_nb_rtt_min, g_nb_rtt_sum / g_nb_rtt_n, g_nb_rtt_max, g_nb_rtt_n, qmax, turns ? (double)qsum / turns : 0, busy, turns, turns / (now - t5));
                else snprintf(m, sizeof m, "ping sin respuesta; cola %u máx, %.2f media por vuelta, %u de %u vueltas con datos (%.0f vueltas/s)", qmax, turns ? (double)qsum / turns : 0, busy, turns, turns / (now - t5));
                g_nb_rtt_min = 1e9; g_nb_rtt_max = g_nb_rtt_sum = 0; g_nb_rtt_n = 0; pthread_mutex_unlock(&g_nb_stlk); nb_log("red:", m); }
            t5 = now; qmax = qsum = turns = busy = 0; } }
    while (f) {
        np_frame *n = f->next; uint64_t span[2] = {(uint64_t)(uintptr_t)f->data, (uint64_t)(uintptr_t)(f->data + f->len)};
        nb_peer *P = g_nb_mode == 1 && f->peer >= 0 && f->peer < NB_PEERS ? &g_nb_pe[f->peer] : NULL;   // anfitrión: de qué invitado es
        if (g_nb_mode == 1 && !P) { g_nb_drop++; free(f); f = n; continue; }
        if (f->len >= 2 && f->data[0] == 0xff && f->data[1] != 'S') { if (g_nb_mode == 1) nb_host_ctl(b, P, f->data, f->len, f->internal); else nb_join_ctl(b, f->data, f->len); free(f); f = n; continue; }
        if (g_nb_mode == 1 && P->hs != 2) { g_nb_drop++; free(f); f = n; continue; }   // nada del invitado entra en el servidor hasta aceptarlo
        if (g_nb_mode == 1 && P->lvl_wait) {   // nivel mínimo: se retiene todo hasta ver el .d2s del invitado (el anfitrión manda, no el número de 'J')
            f->next = NULL; nb_push(&P->lv_h, &P->lv_t, f);
            if (!nb_d2s_head(f->data, f->len)) { f = n; continue; }
            int lvl = f->data[3 + 0x1b]; P->lvl_wait = 0;
            if (lvl < g_nb_minlvl) { char a[8], c[8]; snprintf(a, sizeof a, "%d", lvl); snprintf(c, sizeof c, "%d", g_nb_minlvl); P->left = 1; P->hs = 1;
                nb_free_list(&P->lv_h, &P->lv_t); nb_refuse(P, DM_NX_LEVEL, a, c); f = n; continue; }
            char m[48]; snprintf(m, sizeof m, "nivel %d (mínimo %d)", lvl, g_nb_minlvl); nb_log("anfitrión: el personaje del invitado cumple:", m);
            P->lv_t->next = n; f = P->lv_h; P->lv_h = P->lv_t = NULL; continue; }   // y sigue por orden, ahora sí al servidor
        if (g_nb_mode == 2 && g_nb_js != 3 && !(f->len > 2 && f->data[0] == 0xff)) { g_nb_drop++; free(f); f = n; continue; }
        if (g_nb_mode == 1) {
            if (f->len >= 3 + 0x12b + 16 && f->data[0] == 0x6c && !memcmp(f->data + 3, "\x55\xaa\x55\xaa", 4) && !P->name[0]) {   // primer trozo del personaje del invitado: su nombre
                memcpy(P->name, f->data + 3 + 0x12b, 16); P->name[16] = 0; nb_log("personaje del invitado:", P->name); }
            if (f->len >= 9 && f->data[0] == 0x03 && !memcmp(f->data + 1, f->data + 5, 4)) nb_guest_stop(b, P, f->data + 1);   // parada con el stick
            else if (f->len >= 1 && (f->data[0] == 0x42 || f->data[0] == 0x03)) { nb_ps_disarm(P); P->ps_lastmove = nb_now(); }   // vuelve a andar: nada que corregir
            ((void (*)(void *, uint32_t, uint64_t *))(b + 0x8418cc))(b + NP_SRV, P->cid, span);   // al servidor como cliente remoto
            if (f->len == 1 && f->data[0] == 0x69) { P->left = 1; P->hs = 1; nb_log("anfitrión: el invitado sale de la partida (0x69):", P->name); }   // para volver a entrar hará falta otro 'J' 
        } else if (f->len > 2 && f->data[0] == 0xff && f->data[1] == 'S') { nb_got_save(f->data + 2, f->len - 2); g_nb_in++; free(f); f = n; continue; }
        else if (*(volatile uint32_t *)(b + NP_CONN + 0x14) != 1) { g_nb_drop++; }   // invitado fuera de la partida: lo que llegue ya no es para él
        else { uint64_t pl[2] = {(uint64_t)(uintptr_t)f->data, f->len}; ((void (*)(void *, uint64_t *))(b + 0x8415e4))(b + NP_CONN, pl); }   // al buzón del cliente: {puntero, longitud}
        g_nb_in++; free(f); f = n;
    }
    {   // prueba: DM_NET_TEST_SAVE_AT=<s>: <s> segundos después de conectarse el primer invitado, el servidor guarda a ese cliente (0x5d4980(id), la misma función que usa el juego)
        static double t_conn; static int done; const char *e = getenv("DM_NET_TEST_SAVE_AT"); nb_peer *T = NULL;
        for (int i = 0; i < NB_PEERS && !T; i++) if (g_nb_pe[i].used && g_nb_pe[i].fd >= 0 && g_nb_pe[i].gid >= 0) T = &g_nb_pe[i];
        if (e && g_nb_mode == 1 && !done && T) { double now = nb_now();
            if (!t_conn) t_conn = now; else if (now - t_conn >= atof(e)) { done = 1;
                if (nb_save_client(b, T->gid)) nb_log("prueba: guardado del invitado hecho:", T->name); else nb_log("prueba: no encuentro al invitado en la tabla de clientes del juego", NULL); } } }
    if (g_nb_mode == 1) for (int i = 0; i < NB_PEERS; i++) { nb_peer *P = &g_nb_pe[i];
        if (P->used && P->lvl_wait && nb_now() - P->lvl_t0 > 15) { P->lvl_wait = 0; P->left = 1; P->hs = 1; nb_free_list(&P->lv_h, &P->lv_t); nb_refuse(P, DM_NX_NOCHAR, NULL, NULL); } }
    if (g_nb_mode == 1 && g_np_frames % 30 == 0 && g_nb_host_id >= 0) {   // jugadores que cuenta el servidor (G+0x140: vida de monstruos y experiencia); se apunta cada cambio
        static uint32_t lastn; uint64_t gc = nb_game_client(b, g_nb_host_id), G = gc ? *(volatile uint64_t *)(uintptr_t)(gc + 0x2e0) : 0;
        uint32_t pn = G ? *(volatile uint32_t *)(uintptr_t)(G + 0x140) : 0; if (pn && pn <= 8 && pn != lastn) { char m[64]; snprintf(m, sizeof m, "%u (invitados dentro según el puente: %d)", pn, nb_in_peers()); nb_log("jugadores en la partida:", m); } lastn = pn; }
    if (g_nb_mode == 1 && g_np_frames % 30 == 0) { char me[17]; int ig = *(volatile uint32_t *)(b + NP_SRV + 0x20038) == 1 && nb_my_char(b, me); if (!ig) me[0] = 0;
        pthread_mutex_lock(&g_nb_annlk); g_nb_ann_ingame = ig; g_nb_ann_ely = ig && dm_elysium_active(); strcpy(g_nb_ann_name, me); if (!ig) g_nb_diff = -1; pthread_mutex_unlock(&g_nb_annlk); }
    if (g_nb_mode == 1 && *(volatile uint32_t *)(b + NP_SRV + 0x20038) == 1) {   // autoguardado al recoger objetos (como mucho uno cada 5 s por jugador)
        struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); double now = ts.tv_sec + ts.tv_nsec / 1e9;
        for (int k = -1; k < NB_PEERS; k++) {   // -1 = el anfitrión; luego cada invitado en la partida
            nb_peer *P = k >= 0 ? &g_nb_pe[k] : NULL; if (P && !P->used) continue;
            double *due = P ? &P->pick_due : &g_nb_pick_due, *lst = P ? &P->pick_last : &g_nb_pick_last;
            if (*due && now >= *due && now - *lst >= NB_PICK_MIN) {
                int id = !P ? g_nb_host_id : (P->left || P->hs != 2 ? -1 : P->gid); *due = 0; *lst = now;
                if (nb_save_client(b, id)) nb_log(P ? "autoguardado por recoger objeto: invitado" : "autoguardado por recoger objeto: anfitrión", P ? P->name : NULL); }
            else if (*due && now >= *due) *due = *lst + NB_PICK_MIN; } }
    {   // prueba: DM_NET_TEST_FREEZE_AT=<s>: <s> segundos después de conectar, el bucle del juego se para 12 s (probar el vigilante)
        static double t0; static int done; const char *e = getenv("DM_NET_TEST_FREEZE_AT");
        if (e && g_nb_mode && !done && (g_nb_mode == 1 ? nb_open_peers() > 0 : g_nb_fd >= 0)) { double now = nb_now(); if (!t0) t0 = now; else if (now - t0 >= atof(e)) { done = 1; nb_log("prueba: paro el bucle del juego 12 s", NULL); sleep(12); } } }
    {   // prueba: DM_NET_TEST_PICK_AT=<s>: el invitado manda un 0x16 (recoger) con un id inexistente <s> segundos después de conectar
        static double t0; static int done; const char *e = getenv("DM_NET_TEST_PICK_AT");
        if (e && g_nb_mode == 2 && !done && g_nb_fd >= 0) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); double now = ts.tv_sec + ts.tv_nsec / 1e9;
            if (!t0) t0 = now; else if (now - t0 >= atof(e)) { done = 1; uint8_t pk[17] = {0x16, 0xfe, 0xff, 0xff, 0x7f}; nb_send(pk, sizeof pk); nb_log("prueba: mando recoger (0x16) con id inexistente", NULL); } } }
    {   // prueba: DM_NET_TEST_EXIT_AT=<s>: <s> segundos después de conectar, «Guardar y salir» por la vía original (abrir la página de opciones y, 30 fotogramas después, ExitGame)
        static double t0; static int st; static uint64_t fr; const char *e = getenv("DM_NET_TEST_EXIT_AT");
        if (e && g_nb_mode && st < 2 && (g_nb_mode == 1 ? nb_open_peers() > 0 : g_nb_fd >= 0)) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); double now = ts.tv_sec + ts.tv_nsec / 1e9; void dm_ui_send(const char *, const char *, const char *);
            if (!t0) t0 = now; else if (!st && now - t0 >= atof(e)) { st = 1; fr = g_np_frames; dm_ui_send("PanelManager", "OpenPanel", "PauseLayoutGarden"); nb_log("prueba: abro opciones para guardar y salir", NULL); }
            else if (st == 1 && g_np_frames - fr > 30) { st = 2; dm_ui_send("PausePanelMessage", "ExitGame", ""); nb_log("prueba: ExitGame (guardar y salir)", NULL); } } }
    if (g_nb_exit_req) { static int st; static uint64_t fr; void dm_ui_send(const char *, const char *, const char *);   // «Guardar y salir» por la vía original
        if (*(volatile uint32_t *)(b + NP_CONN + 0x14) != 1) { g_nb_exit_req = 0; st = 0; }
        else if (!st) { st = 1; fr = g_np_frames; dm_ui_send("PanelManager", "OpenPanel", "PauseLayoutGarden"); }
        else if (st == 1 && g_np_frames - fr > 30) { st = 2; dm_ui_send("PausePanelMessage", "ExitGame", ""); } }
    {   static uint32_t prev; uint32_t cm = *(volatile uint32_t *)(b + NP_CONN + 0x14);
        if (g_nb_mode == 2 && prev == 1 && cm != 1) {
            if (g_nb_js == 3 && g_nb_fd >= 0) { uint8_t lv = 0x69; nb_send(&lv, 1); nb_log("invitado: salgo de la partida, aviso al anfitrión (0x69)", NULL); }
            if (g_nb_js == 3) g_nb_js = 1; g_nb_jsent = 0; g_nb_jd2s_n = 0; nb_free_list(&g_nb_hold_h, &g_nb_hold_t); nb_free_list(&g_nb_sb_h, &g_nb_sb_t); g_nb_sb_on = g_nb_sb_ready = 0; nb_free_list(&g_nb_loc_h, &g_nb_loc_t); }
        if (g_nb_mode == 2 && prev != 1 && cm == 1 && g_nb_js != 3 && g_nb_guard[0] && g_nb_jsent == 0 && !g_nb_link) { pthread_mutex_lock(&g_nb_svlk); g_nb_guard[0] = 0; pthread_mutex_unlock(&g_nb_svlk); }   // nueva partida en solitario: sus guardados vuelven a contar
        if (g_nb_notice && cm == 1) { static uint64_t f0; if (!f0) f0 = g_np_frames; else if (g_np_frames - f0 > 60) { dm_game_notice(b, g_nb_notice); free(g_nb_notice); g_nb_notice = NULL; f0 = 0; } }
        prev = cm; }
    if (g_nb_want_commit && *(volatile uint32_t *)(b + NP_CONN + 0x14) != 1) {   // ya fuera de la partida: no habrá confirmación de guardado; se escribe directo (atómico) en el directorio confirmado y en el de trabajo
        g_nb_want_commit = 0; const char *h = getenv("DM_HOME"); char d[1100];
        if (h) { snprintf(d, sizeof d, "%s/save", h); nb_pre_commit(d); snprintf(d, sizeof d, "%s/save.work", h); struct stat st2; if (!stat(d, &st2)) nb_pre_commit(d); nb_log("invitado fuera de partida: .d2s del anfitrión escrito directo en save/", NULL); } }
    if (g_nb_want_commit) { int dm_request_save(void); if (dm_request_save()) { g_nb_want_commit = 0; nb_log("invitado: pido guardado local para confirmar la copia del anfitrión", NULL); } }
    static uint64_t last; uint64_t s = g_nb_in + g_nb_out; if (s / 200 != last / 200) { char m[96]; snprintf(m, sizeof m, "entrada %llu salida %llu descartados %llu", (unsigned long long)g_nb_in, (unsigned long long)g_nb_out, (unsigned long long)g_nb_drop); nb_log("contadores", m); } last = s;
}
// Llamados desde los puntos de observación (pueden cambiar registros x0-x8)
// ¿Primer trozo de la subida de un PERSONAJE? El alijo compartido (.d2i) también empieza por 55aa55aa, pero detrás va su tipo
// (2); en el .d2s va la versión (0x69 en la 3.4). Sin esto, las páginas del alijo pisaban la semilla.
// First chunk of a CHARACTER upload? Shared stash pages also start with 55aa55aa, followed by their type (2) instead of the version.
static int nb_d2s_head(const uint8_t *p, uint64_t n) { uint32_t v; if (n < 3 + NB_D2S_SEED + 4 || p[0] != 0x6c || memcmp(p + 3, "\x55\xaa\x55\xaa", 4)) return 0;
    memcpy(&v, p + 7, 4); return v >= 0x60 && v < 0x100; }
// El servidor comprueba la suma de control del .d2s (+0x0c; s = rotl(s, 1) + byte con el campo a 0): con solo cambiar la semilla, la
// partida local daba error fatal al entrar. Por eso la subida entera (trozos 0x6c de 255 bytes, tamaño en +8) se retiene hasta tenerla
// completa (nb_on_c2s), y en el bombeo se cambia la semilla, se rehace la suma y los trozos siguen su camino en el mismo orden.
// The server checks the .d2s checksum: the whole upload is held until complete, then seed + checksum are rewritten in the pump.
static void nb_seed_release(uint8_t *b) {
    uint8_t *d = g_nb_sb_size && g_nb_sb_size <= 0x40000 ? calloc(1, g_nb_sb_size) : NULL; uint32_t k = 0;
    if (d && g_nb_sb_ready) { for (np_frame *f = g_nb_sb_h; f && k < g_nb_sb_size; f = f->next) if (f->len > 3 && f->data[0] == 0x6c) { uint32_t c = f->len - 3; if (c > g_nb_sb_size - k) c = g_nb_sb_size - k; memcpy(d + k, f->data + 3, c); k += c; } }
    if (d && k == g_nb_sb_size) {
        memcpy(d + NB_D2S_SEED, &g_nb_host_seed, 4); memset(d + NB_D2S_CKS, 0, 4); uint32_t cs = 0; for (uint32_t i = 0; i < k; i++) cs = ((cs << 1) | (cs >> 31)) + d[i];
        uint8_t *h = g_nb_sb_h->data; memcpy(h + 3 + NB_D2S_SEED, &g_nb_host_seed, 4); memcpy(h + 3 + NB_D2S_CKS, &cs, 4);
        char m[64]; snprintf(m, sizeof m, "%08x → %08x", g_nb_seed_orig, g_nb_host_seed); nb_log("invitado: mi partida local usa el mapa del anfitrión, semilla", m);
    } else { g_nb_seed_orig = 0; nb_log("invitado: no pude reunir mi personaje para cambiarle el mapa; sigue con el suyo", NULL); }
    free(d);
    int n = 0; for (np_frame *f = g_nb_sb_h, *nx; f; f = nx, n++) { nx = f->next; f->next = NULL;   // en orden: copia para el anfitrión y al servidor local
        if (f->data[0] == 0x6c && f->len > 3) { uint32_t c = f->len - 3; if (c > sizeof g_nb_jd2s - g_nb_jd2s_n) c = sizeof g_nb_jd2s - g_nb_jd2s_n; memcpy(g_nb_jd2s + g_nb_jd2s_n, f->data + 3, c); g_nb_jd2s_n += c; }
        uint64_t span[2] = {(uint64_t)(uintptr_t)f->data, (uint64_t)(uintptr_t)(f->data + f->len)};
        g_nb_ghost_pass = 1; ((void (*)(void *, uint32_t, uint64_t *))(b + 0x8418cc))(b + NP_SRV, 0, span); g_nb_ghost_pass = 0;
        nb_push(&g_nb_hold_h, &g_nb_hold_t, f); }
    g_nb_sb_h = g_nb_sb_t = NULL; g_nb_sb_on = g_nb_sb_ready = 0; g_nb_sb_size = g_nb_sb_got = 0;
    nb_try_join();
}
static void nb_on_c2s(uint64_t *r) {   // punto 25: entrada al buzón del servidor
    if (g_nb_mode == 1) { const uint64_t *sp = (const uint64_t *)(uintptr_t)r[2]; uint32_t cli = (uint32_t)r[1];
        nb_peer *P = cli ? nb_peer_cid(cli) : NULL;
        if (sp[1] > sp[0] && *(const uint8_t *)(uintptr_t)sp[0] == 0x16 && (cli == 0 || P)) { double now = nb_now(), *due = P ? &P->pick_due : &g_nb_pick_due;
            if (!*due) *due = now + NB_PICK_DELAY; } }   // recoge un objeto: guardado de ese jugador en NB_PICK_DELAY s (en el bombeo, nunca desde aquí)
    if (g_nb_mode == 1 && (uint32_t)r[1] == 0) { const uint64_t *sp = (const uint64_t *)(uintptr_t)r[2]; const uint8_t *p = (const uint8_t *)(uintptr_t)sp[0];   // mi propia subida: mi semilla
        if (sp[1] > sp[0] && nb_d2s_head(p, sp[1] - sp[0])) {
            uint32_t sd; memcpy(&sd, p + 3 + NB_D2S_SEED, 4); if (sd != g_nb_my_seed) { char m[24]; snprintf(m, sizeof m, "%08x", sd); nb_log("anfitrión: semilla del mapa de mi partida", m); } g_nb_my_seed = sd; } }
    if (g_nb_mode != 2 || (uint32_t)r[1] != 0 || g_nb_fd < 0 || g_nb_js == 4) return;
    const uint64_t *sp = (const uint64_t *)(uintptr_t)r[2]; if (!(sp[1] > sp[0] && sp[1] - sp[0] < 0x10000)) return;
    const uint8_t *p = (const uint8_t *)(uintptr_t)sp[0]; uint32_t n = (uint32_t)(sp[1] - sp[0]);
    if (g_nb_ghost_pass) return;   // la orden la inyecta el propio puente para la partida local (nb_ghost_leave)
    if (g_nb_js == 3) { nb_send(p, n);
        // y NO al servidor local (ver nb_ghost_leave): cliente inexistente = el servidor local descarta la orden, como en S.vt5.
        // ...and NOT to the local server (see nb_ghost_leave): an unknown client id makes it drop the order.
        static int keep = -1; if (keep < 0) { const char *e = getenv("DM_NET_GHOST"); keep = e && *e == '0'; } if (!keep) { r[1] = 0x7ffe; g_nb_drop++; } return; }
    if (!g_nb_sb_on && nb_d2s_head(p, n)) {   // primer trozo de mi personaje: ¿hay que pasarlo al mapa del anfitrión? (ver g_nb_my_seed)
        uint32_t sd; memcpy(&sd, p + 3 + NB_D2S_SEED, 4); g_nb_seed_orig = 0;
        if (g_nb_js == 1 && g_nb_host_seed && sd != g_nb_host_seed) { g_nb_seed_orig = sd; g_nb_sb_on = 1; g_nb_sb_t0 = nb_now(); memcpy(&g_nb_sb_size, p + 3 + 8, 4); g_nb_sb_got = 0; } }
    if (g_nb_sb_on) {   // retenida entera (ni al servidor local ni a la lista para el anfitrión) hasta el bombeo
        nb_push(&g_nb_sb_h, &g_nb_sb_t, nb_frame(p, n)); if (p[0] == 0x6c && n > 3) g_nb_sb_got += n - 3; if (g_nb_sb_got >= g_nb_sb_size) g_nb_sb_ready = 1;
        r[1] = 0x7ffe; return; }
    nb_push(&g_nb_hold_h, &g_nb_hold_t, nb_frame(p, n));   // retenido hasta que el anfitrión acepte
    if (p[0] == 0x6c && n > 3) { uint32_t k = n - 3; if (k > sizeof g_nb_jd2s - g_nb_jd2s_n) k = sizeof g_nb_jd2s - g_nb_jd2s_n; memcpy(g_nb_jd2s + g_nb_jd2s_n, p + 3, k); g_nb_jd2s_n += k; }
    nb_try_join();
}
static void nb_on_s2c(uint64_t *r) {   // punto 26: S.vt5(S, cliente, {ini, fin})
    uint32_t cli = (uint32_t)r[1];
    if (g_nb_mode == 1 && cli == 0) {   // «flags de la partida» que el servidor manda a mi cliente al entrar: 01 dificultad u32 u8 u8 (8 bytes)
        const uint64_t *sp = (const uint64_t *)(uintptr_t)r[2]; const uint8_t *p = (const uint8_t *)(uintptr_t)sp[0];
        if (sp[1] - sp[0] == 8 && p[0] == 0x01 && p[1] <= 2 && g_nb_diff != p[1]) { g_nb_diff = p[1]; static const char *dn[3] = {"normal", "pesadilla", "infierno"}; nb_log("anfitrión: dificultad de mi partida:", dn[p[1]]); } }
    nb_peer *P = g_nb_mode == 1 && cli ? nb_peer_cid(cli) : NULL;   // anfitrión: lo que el servidor manda a ese cliente de transporte sale por el socket de ese invitado
    if (P && P->hs == 2) { const uint64_t *sp = (const uint64_t *)(uintptr_t)r[2]; if (sp[1] > sp[0] && sp[1] - sp[0] < 0x10000) nb_psend(P, (const uint8_t *)(uintptr_t)sp[0], (uint32_t)(sp[1] - sp[0])); }
    else if (g_nb_mode == 2 && cli == 0 && g_nb_link && g_nb_js != 4) {   // el servidor local ya no habla con este cliente, salvo el saludo 0xaf;
        const uint64_t *sp = (const uint64_t *)(uintptr_t)r[2]; uint8_t op = sp[1] > sp[0] ? *(const uint8_t *)(uintptr_t)sp[0] : 0;   // hasta la aceptación se guarda copia por si rechazan
        if (op != 0xaf) { if (g_nb_js != 3 && sp[1] - sp[0] < 0x10000) nb_push(&g_nb_loc_h, &g_nb_loc_t, nb_frame((const uint8_t *)(uintptr_t)sp[0], (uint32_t)(sp[1] - sp[0]))); r[1] = 0x7ffe; g_nb_drop++; } }
}
static void nb_on_vt4(uint64_t *r) {   // punto 28: S.vt4(S, cliente) — con DM_NET_FAKE_CONN=1 el remoto cuenta como conectado (se le pregunta por el 0)
    static int fake = -1; if (fake < 0) { const char *e = getenv("DM_NET_FAKE_CONN"); fake = e && *e == '1'; }
    if (fake && g_nb_mode == 1 && r[1] && nb_peer_cid((uint32_t)r[1])) r[1] = 0;
}
