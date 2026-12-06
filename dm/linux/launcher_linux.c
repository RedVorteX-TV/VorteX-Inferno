// SPDX-License-Identifier: MIT
// Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
// Linux 启动器（DM_LINUX）：进游戏前的一屏设置，手柄 / 键盘 / 触屏都能操作，西班牙语或英语（按系统语言）。
// 选项写进 <DM_HOME>/launcher.cfg，下次照用；每项变成一个环境变量交给宿主（启动环境里已设的变量优先，不覆盖：Steam 启动参数照样管用）。
// 「启动时显示」关掉后：开机时按住 Select / Back（键盘 Shift）或设 DM_LAUNCHER=1 仍能叫出来。DM_NO_LAUNCHER=1 直接跳过。
// 字形：font8x8（公有领域，dm/linux/font8x8/），一张 128×128 的贴图图集，按整数倍放大。
// Linux launcher (DM_LINUX): one settings screen before the game, usable with a controller, keyboard or touch, in Spanish or English (system language).
// Choices are saved to <DM_HOME>/launcher.cfg and reused next time; each becomes an environment variable for the host (variables already set by the
// launch environment win and are not overwritten, so Steam launch options keep working).
// With "Show at startup" off: holding Select / Back (Shift on a keyboard) at launch, or DM_LAUNCHER=1, still brings it up. DM_NO_LAUNCHER=1 skips it.
// Glyphs: font8x8 (public domain, dm/linux/font8x8/), one 128x128 atlas texture scaled by whole numbers.
#include "../host/dm.h"
#include "../host/dm_vortex_version.h"
#include "../host/dm_netproto.h"
#if __has_include("../host/dm_online.h")   // VX_ONLINE: online por Internet sin servidores; quitarlo = borrar dm/host/dm_online.h (docs/ONLINE.md)
#define VXO_LOG(...) LOG("launcher: " __VA_ARGS__)
#include "../host/dm_online.h"
#endif
#include "../host/game_addrs.h"
#include "font8x8/font8x8_latin.h"
#include "save_transfer.h"
#include <SDL2/SDL.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/tcp.h>
#include <poll.h>

#define NV 8
typedef struct {
    const char *key, *es, *en, *hint_es, *hint_en;
    int n, def;
    const char *ves[NV], *ven[NV], *val[NV];
} opt_t;

// val：交给宿主的值；空串 = 不设（用宿主缺省）| val: the value handed to the host; empty = not set (host default)
static const opt_t k_opt[] = {
    { "lang", "Idioma del juego", "Game language",
      "Texto y voces del juego a la vez. Las voces van en ese idioma si tus archivos las traen; si no, en inglés.",
      "Game text and voices together. Voices use that language when your files include it, otherwise English.",
      8, 0, { "Como en el juego", "Español (España)", "Español (Latam)", "English", "Português (Brasil)", "Ruso", "Coreano", "Chino" },
            { "Same as in-game", "Spanish (Spain)", "Spanish (Latam)", "English", "Portuguese (Brazil)", "Russian", "Korean", "Chinese" },
            { "", "2", "10", "0", "12", "7", "5", "8" } },
    { "res", "Resolución", "Resolution",
      "Resolución de salida. 720p es la de Switch en portátil; 1080p, la nativa de la pantalla (más nítida, más consumo).",
      "Output resolution. 720p matches the Switch in handheld mode; 1080p is the screen's native one (sharper, more power).",
      3, 1, { "720p (Switch portátil)", "900p (por defecto)", "1080p (nativa)" }, { "720p (Switch handheld)", "900p (default)", "1080p (native)" }, { "720", "", "1080" } },
    { "scale3d", "Calidad 3D", "3D quality",
      "Escala del mundo 3D respecto a la salida. Automática baja sola si caen los FPS; 100 % es la más nítida.",
      "Scale of the 3D world relative to the output. Automatic lowers itself when FPS drop; 100% is the sharpest.",
      4, 0, { "Automática", "70 %", "85 %", "100 %" }, { "Automatic", "70%", "85%", "100%" }, { "", "0.70", "0.85", "1.0" } },
    { "fps", "Límite de FPS", "FPS limit",
      "30 FPS ahorra batería y temperatura y da una imagen más estable.",
      "30 FPS saves battery and heat and gives a steadier picture.",
      2, 0, { "60", "30" }, { "60", "30" }, { "", "30" } },
    { "fpscounter", "Contador de FPS", "FPS counter",
      "Muestra los FPS reales en la esquina superior izquierda de la imagen.",
      "Shows the real FPS in the top-left corner of the picture.",
      2, 0, { "No", "Sí" }, { "No", "Yes" }, { "0", "1" } },
    { "deadzone", "Zona muerta sticks", "Stick deadzone",
      "Súbela si el personaje se mueve solo; bájala si al stick le cuesta reaccionar.",
      "Raise it if the character moves on its own; lower it if the stick feels slow to react.",
      5, 2, { "5 %", "10 %", "15 %", "20 %", "25 %" }, { "5%", "10%", "15%", "20%", "25%" }, { "5", "10", "", "20", "25" } },
    { "rumble", "Vibración del mando", "Controller rumble",
      "La vibración del propio juego (hechizos, golpes, daño recibido), como en consola.",
      "The game's own rumble (spells, hits, damage taken), as on console.",
      2, 0, { "Sí", "No" }, { "Yes", "No" }, { "1", "0" } },
    { "glyph", "Iconos de botones", "Button icons",
      "Qué iconos de botones muestra el juego. Automático los elige según el mando.",
      "Which button icons the game shows. Automatic picks them from the controller.",
      4, 0, { "Automático", "Xbox", "PlayStation", "Switch" }, { "Automatic", "Xbox", "PlayStation", "Switch" }, { "", "xbox", "ps", "switch" } },
    { "voice", "Voces", "Voices",
      "Idioma de las voces. Como el texto: en español si el juego está en español y tus archivos traen esas voces.",
      "Voice language. Same as text: Spanish voices when the game text is Spanish and your files include them.",
      3, 0, { "Como el texto", "Español", "English" }, { "Same as text", "Spanish", "English" }, { "auto", "es", "en" } },
    { "hud", "Interfaz", "Interface",
      "Mando: la interfaz de consola. Táctil: la de la versión Android, para jugar con la pantalla.",
      "Controller: the console interface. Touch: the Android version's, for playing on the screen.",
      2, 0, { "Mando", "Táctil" }, { "Controller", "Touch" }, { "", "1" } },
    { "window", "Pantalla", "Display",
      "Ventana solo es útil en el escritorio (F11 alterna durante el juego).",
      "Window is only useful on the desktop (F11 toggles it in game).",
      2, 0, { "Completa", "Ventana" }, { "Fullscreen", "Window" }, { "", "1" } },
    { "update", "Actualizaciones", "Updates",
      "Al abrir, mira si hay una versión nueva de VorteX Inferno en GitHub y te ofrece instalarla (en multijugador todos necesitáis la misma).",
      "On start, checks GitHub for a new VorteX Inferno version and offers to install it (multiplayer needs everyone on the same one).",
      2, 0, { "Buscar al iniciar", "No" }, { "Check at startup", "No" }, { "1", "0" } },
    { "launcher", "Mostrar al iniciar", "Show at startup",
      "Si lo desactivas, mantén Select al abrir la AppImage para volver a verlo.",
      "If you turn it off, hold Select while opening the AppImage to see it again.",
      2, 0, { "Sí", "No" }, { "Yes", "No" }, { "1", "0" } },
};
enum { NOPT = sizeof k_opt / sizeof k_opt[0] };
static const char *k_env[NOPT] = { "DM_GAME_LANG", "DM_GAME_RES", "DM_3D_SCALE", "DM_PRESENT_HZ", "DM_FPS_COUNTER", "DM_PAD_DEADZONE", "DM_RUMBLE", "DM_PAD_GLYPH", "DM_VOICE", "DM_LINUX_TOUCH", "DM_WINDOWED", NULL, NULL };

static int g_sel[NOPT], g_es;
static char g_where[200];   // «Instalado en: …» en la cabecera (solo si se puede mover: hay run.sh) | header "Installed in: …" (only when it can be moved)
static char g_cfg[1200];
static char g_net_addr[64] = "192.168.1.2:4000";   // última dirección manual de «Unirse» | last manual address for "Join"
// Pestaña Multijugador | Multiplayer tab. g_mp_mode: 0 solo, 1 crear partida, 2 unirse (no se recuerda: siempre empieza en solo)
// Se recuerdan el nombre, el nivel mínimo y el máximo; la contraseña solo si el jugador lo pide (g_mp_keep). | name/min level/max are remembered
static int g_tab, g_mp_mode, g_mp_minlvl, g_mp_max = DM_NET_DEFAULT_PLAYERS, g_mp_keep, g_mp_diff;   // g_mp_diff: filtro 0 todas, 1 normal, 2 pesadilla, 3 infierno
static char g_mp_name[4 * DM_NET_NAME_MAX + 1], g_mp_pass[4 * DM_NET_PASS_MAX + 1], g_mp_search[4 * DM_NET_NAME_MAX + 1];
#ifdef VX_ONLINE
// Online sin servidores: g_mp_public = abrir la partida a Internet (el puerto en el router, desde este equipo); g_net_code = lo último
// que se escribió en «Código de partida». La comprobación del router va en un hilo; g_vx_* es su resultado. | serverless online state
static int g_mp_public; static char g_net_code[128];
static SDL_atomic_t g_vx_state;   // 0 nada, 1 comprobando, 2 hecho | 0 idle, 1 checking, 2 done
static vxo_status_t g_vx_st; static vxo_map_t g_vx_map;
static int vx_check_thread(void *arg) { (void)arg; vxo_status_t st; vxo_open(4000, &st, &g_vx_map); g_vx_st = st; SDL_AtomicSet(&g_vx_state, 2); return 0; }
static int vx_close_thread(void *arg) { (void)arg; vxo_close(4000, &g_vx_map); return 0; }
static void vx_check_start(void) { if (SDL_AtomicGet(&g_vx_state) == 1) return; SDL_AtomicSet(&g_vx_state, 1); SDL_Thread *t = SDL_CreateThread(vx_check_thread, "vxo", NULL); if (t) SDL_DetachThread(t); else SDL_AtomicSet(&g_vx_state, 0); }
#endif
static const int k_lvls[] = {0, 2, 5, 10, 15, 20, 25, 30, 35, 40, 45, 50, 55, 60, 65, 70, 75, 80, 85, 90, 95, 99};   // nivel mínimo (0 = no) | min level

static void cfg_load(void) {
    for (int i = 0; i < NOPT; i++) g_sel[i] = k_opt[i].def;
    FILE *f = fopen(g_cfg, "r"); if (!f) return;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '='); if (!eq) continue; *eq = 0;
        eq[1 + strcspn(eq + 1, "\r\n")] = 0;
        if (!strcmp(line, "net_addr")) { snprintf(g_net_addr, sizeof g_net_addr, "%s", eq + 1); continue; }
        if (!strcmp(line, "net_name")) { dm_net_clean_name(g_mp_name, sizeof g_mp_name, eq + 1, DM_NET_NAME_MAX); continue; }
        if (!strcmp(line, "net_minlvl")) { int v = atoi(eq + 1); g_mp_minlvl = v >= 0 && v <= 99 ? v : 0; continue; }
        if (!strcmp(line, "net_max")) { int v = atoi(eq + 1); g_mp_max = v < 2 ? 2 : v > DM_NET_MAX_PLAYERS ? DM_NET_MAX_PLAYERS : v; continue; }
        if (!strcmp(line, "net_keeppass")) { g_mp_keep = atoi(eq + 1) == 1; continue; }
        if (!strcmp(line, "net_pass")) { snprintf(g_mp_pass, sizeof g_mp_pass, "%s", eq + 1); continue; }
#ifdef VX_ONLINE
        if (!strcmp(line, "net_public")) { g_mp_public = atoi(eq + 1) == 1; continue; }
        if (!strcmp(line, "net_code")) { snprintf(g_net_code, sizeof g_net_code, "%s", eq + 1); continue; }
#endif
        for (int i = 0; i < NOPT; i++) if (!strcmp(line, k_opt[i].key)) { int v = atoi(eq + 1); if (v >= 0 && v < k_opt[i].n) g_sel[i] = v; }
    }
    fclose(f);
}
static void cfg_save(void) {
    FILE *f = fopen(g_cfg, "w"); if (!f) { LOG("launcher: no se pudo guardar %s", g_cfg); return; }
    for (int i = 0; i < NOPT; i++) fprintf(f, "%s=%d\n", k_opt[i].key, g_sel[i]);
    if (*g_net_addr) fprintf(f, "net_addr=%s\n", g_net_addr);
    fprintf(f, "net_name=%s\nnet_minlvl=%d\nnet_max=%d\nnet_keeppass=%d\n", g_mp_name, g_mp_minlvl, g_mp_max, g_mp_keep);
    if (g_mp_keep && *g_mp_pass) fprintf(f, "net_pass=%s\n", g_mp_pass);   // solo si el jugador lo pide | only if the player asks
#ifdef VX_ONLINE
    fprintf(f, "net_public=%d\n", g_mp_public); if (*g_net_code) fprintf(f, "net_code=%s\n", g_net_code);
#endif
    fclose(f);
}
static int opt_index(const char *key) { for (int i = 0; i < NOPT; i++) if (!strcmp(k_opt[i].key, key)) return i; return -1; }

// 把选择变成环境变量（启动环境已设的不动）| turn the choices into environment variables (ones set by the launch environment are left alone)
static void apply(void) {
    for (int i = 0; i < NOPT; i++) {
        if (!k_env[i]) continue;
        const char *v = k_opt[i].val[g_sel[i]];
        if (!*v || getenv(k_env[i])) continue;
        if (!strcmp(k_opt[i].key, "res")) {   // 短边 → 按屏幕比例的 WxH（16:9 或更方的屏用 16:9）| short side -> WxH at the screen aspect (16:9 for 16:9 or squarer screens)
            int h = atoi(v); SDL_DisplayMode m; double a = 16.0 / 9;
            if (!SDL_GetDesktopDisplayMode(0, &m) && m.w > 0 && m.h > 0) { double s = m.w > m.h ? (double)m.w / m.h : (double)m.h / m.w; if (s > a + 0.01) a = s; }
            char r[32]; snprintf(r, sizeof r, "%dx%d", (int)(h * a / 8 + 0.5) * 8, h); setenv("DM_GAME_RES", r, 1);
        } else setenv(k_env[i], v, 1);
    }
    if (g_mp_mode == 1 && !getenv("DM_NET_JOIN")) {   // crear partida: opciones para el puente (DM_NET_*; las del entorno mandan) | host options for the bridge
        char v[16]; if (!getenv("DM_NET_HOST")) setenv("DM_NET_HOST", "4000", 1);
        if (*g_mp_name) setenv("DM_NET_NAME", g_mp_name, 0);
        snprintf(v, sizeof v, "%d", g_mp_minlvl); setenv("DM_NET_MINLVL", v, 0);
        snprintf(v, sizeof v, "%d", g_mp_max); setenv("DM_NET_MAX", v, 0);
        if (*g_mp_pass) setenv("DM_NET_PASS", g_mp_pass, 0);
#ifdef VX_ONLINE
        if (g_mp_public) setenv("DM_NET_PUBLIC", "1", 0);
        if (getenv("DM_NET_PUBLIC")) LOG("launcher: multijugador: abrir a Internet (DM_NET_PUBLIC=%s)", getenv("DM_NET_PUBLIC"));
#endif
        LOG("launcher: multijugador: partida «%s», nivel mínimo %s, máximo %s, %s", getenv("DM_NET_NAME") ? getenv("DM_NET_NAME") : "", getenv("DM_NET_MINLVL"), getenv("DM_NET_MAX"),
            getenv("DM_NET_PASS") ? "con contraseña" : "sin contraseña");
    }
    for (int i = 0; i < NOPT; i++) if (k_env[i] && getenv(k_env[i])) LOG("launcher: %s=%s", k_env[i], getenv(k_env[i]));
    if (getenv("DM_NET_HOST")) LOG("launcher: multijugador: crear partida en el puerto %s", getenv("DM_NET_HOST"));
    if (getenv("DM_NET_JOIN")) LOG("launcher: multijugador: unirse a %s", getenv("DM_NET_JOIN"));
}

// ---- 文字 | text ----
static SDL_Texture *g_font;
static SDL_Texture *font_atlas(SDL_Renderer *r) {
    SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, 128, 256, 32, SDL_PIXELFORMAT_RGBA32);
    if (!s) return NULL;
    SDL_FillRect(s, NULL, 0);
    for (int c = 0; c < 256; c++) {
        const unsigned char *g = c < 128 ? font8x8_basic[c] : c >= 0xA0 ? font8x8_ext_latin[c - 0xA0] : font8x8_basic[0];
        for (int y = 0; y < 8; y++) for (int x = 0; x < 8; x++)
            if (g[y] >> x & 1) ((Uint32 *)((Uint8 *)s->pixels + (c / 16 * 8 + y) * s->pitch))[c % 16 * 8 + x] = 0xffffffffu;
    }
    SDL_Texture *t = SDL_CreateTextureFromSurface(r, s); SDL_FreeSurface(s);
    if (t) SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
    return t;
}
static int utf8_next(const char **p) {   // 只要 Latin-1 范围 | only the Latin-1 range is needed
    const unsigned char *s = (const unsigned char *)*p; int c = *s++;
    if (c >= 0xC0 && c < 0xE0 && (*s & 0xC0) == 0x80) { c = (c & 0x1F) << 6 | (*s++ & 0x3F); }
    else if (c >= 0x80) { while ((*s & 0xC0) == 0x80) s++; c = '?'; }
    *p = (const char *)s; return c > 255 ? '?' : c;
}
static int text_w(const char *t, int sc) { int n = 0; while (*t) { utf8_next(&t); n++; } return n * 8 * sc; }
static void text(SDL_Renderer *r, const char *t, int x, int y, int sc, SDL_Color col) {
    SDL_SetTextureColorMod(g_font, col.r, col.g, col.b);
    while (*t) { int c = utf8_next(&t);
        SDL_Rect src = { c % 16 * 8, c / 16 * 8, 8, 8 }, dst = { x, y, 8 * sc, 8 * sc };
        SDL_RenderCopy(r, g_font, &src, &dst); x += 8 * sc; }
}
static void text_wrap(SDL_Renderer *r, const char *t, int x, int y, int maxw, int sc, SDL_Color col) {
    char line[256], word[128]; line[0] = 0; const char *p = t;
    while (*p) {
        size_t k = strcspn(p, " "); if (k >= sizeof word) k = sizeof word - 1; memcpy(word, p, k); word[k] = 0; p += k; while (*p == ' ') p++;
        char cand[400]; snprintf(cand, sizeof cand, "%s%s%s", line, *line ? " " : "", word);
        if (*line && text_w(cand, sc) > maxw) { text(r, line, x, y, sc, col); y += 10 * sc; snprintf(line, sizeof line, "%s", word); }
        else snprintf(line, sizeof line, "%s", cand);
    }
    if (*line) text(r, line, x, y, sc, col);
}

// ---- 画面 | drawing ----
// Dos pestañas: «Juego» (las opciones de siempre) y «Multijugador». R1 / L1 (RB / LB, R / L según los iconos), Tab en el teclado o tocar la pestaña.
// Two tabs: "Game" (the usual options) and "Multiplayer". R1 / L1 (RB / LB, R / L by the icon set), Tab on a keyboard or tapping the tab.
// Con 13 opciones (contador de FPS y vibración) las filas van a 31 px y los botones a 48 para que quepan la ayuda y la leyenda | 13 options: tighter rows
enum { LW = 1280, LH = 720, ROW_Y = 168, ROW_H = 31, TAB_Y = 118, TAB_H = 40, PLAY_H = 48, PLAY_Y = ROW_Y + NOPT * ROW_H + 14,
#ifdef VX_ONLINE
       GAME_SLOTS = 6 };   // una fila menos de partidas para «Código de partida» | one game row less for "Game code"
#else
       GAME_SLOTS = 7 };
#endif
static const SDL_Rect k_tab[2] = {{40, TAB_Y, 160, TAB_H}, {210, TAB_Y, 316, TAB_H}};
static void local_ips(char *o, size_t n);

static int held_select(void) {   // 开机时按住 Select / Back（或 Shift）| Select / Back (or Shift) held at launch
    for (int i = 0; i < SDL_NumJoysticks(); i++) if (SDL_IsGameController(i)) {
        SDL_GameController *c = SDL_GameControllerOpen(i);
        if (c) { SDL_GameControllerUpdate(); int b = SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_BACK); SDL_GameControllerClose(c); if (b) return 1; }
    }
    return (SDL_GetModState() & KMOD_SHIFT) != 0;
}

// 游戏现在的文字语言（存档的 Settings.json 里 "Language"；2 esES / 10 esMX）：-1 = 还没有 | the game's current text language ("Language" in the
// save's Settings.json; 2 esES / 10 esMX): -1 = none yet. Steam's game mode often runs with LANG=en_US even when the player plays in Spanish
static int game_lang(const char *home) {
    char p[1300]; const char *sv = getenv("DM_SAVE");
    if (sv && *sv) snprintf(p, sizeof p, "%s/Settings/Settings.json", sv); else snprintf(p, sizeof p, "%s/save/Settings/Settings.json", home);
    FILE *f = fopen(p, "rb"); if (!f) return -1;
    static char b[65536]; size_t n = fread(b, 1, sizeof b - 1, f); fclose(f); b[n] = 0;
    const char *k = strstr(b, "\"Language\""), *c = k ? strchr(k + 10, ':') : NULL; return c ? atoi(c + 1) : -1;
}


// ---- Preparar juego | Prepare the game ----
// Si no hay paquete de importación y la AppImage lleva su run.sh (usr/share/vortex-inferno/run.sh), el launcher lo hace él: eliges con el mando el
// .nsp base, el de la actualización, el del DLC Reign of the Warlock y tu prod.keys, y ejecuta run.sh sin terminal (contenedor, herramientas, extracción, paquete, comprobación
// e instalación en ~/Games/VorteX-Inferno) mostrando su avance. Al acabar abre la AppImage instalada. Nada del juego ni de tus claves sale de tu equipo.
// With no import pack and a run.sh inside the AppImage, the launcher does it itself: pick the base .nsp, the update .nsp, the Reign of the Warlock DLC .nsp and prod.keys with the
// controller, and it runs run.sh without a terminal (container, tools, extraction, pack, check and install in ~/Games/VorteX-Inferno), showing its progress.
// When done it opens the installed AppImage. Nothing from the game or your keys leaves your device.
typedef struct { char path[1024]; long long size; int score; } fent_t;
static fent_t *g_fl; static int g_fn, g_fcap;
static int scan_skip(const char *n) {
    static const char *const sk[] = { "containers", "Steam", ".steam", "steamapps", "compatdata", "shadercache", "dm-work", "vortex-inferno-build", "d2r-build",
                                      "node_modules", ".git", ".cache", ".var", ".mozilla", ".npm", ".cargo", ".rustup", "proc", "sys",
                                      DM_VORTEX_NAME, "D2R Mobile", "D2R Vortex", NULL };
    for (int i = 0; sk[i]; i++) if (!strcmp(n, sk[i])) return 1;
    return 0;
}
static int ends_ci(const char *s, const char *suf) { size_t a = strlen(s), b = strlen(suf); return a >= b && !strcasecmp(s + a - b, suf); }
static void scan_dir(const char *dir, int depth, int *budget) {
    DIR *d = opendir(dir); if (!d) return;
    struct dirent *e;
    while (*budget > 0 && (e = readdir(d))) {
        --*budget; const char *n = e->d_name;
        if (!strcmp(n, ".") || !strcmp(n, "..")) continue;
        char p[1024]; if ((size_t)snprintf(p, sizeof p, "%s/%s", dir, n) >= sizeof p) continue;
        struct stat st; if (lstat(p, &st)) continue;
        if (S_ISDIR(st.st_mode)) { if (depth > 0 && !scan_skip(n)) scan_dir(p, depth - 1, budget); continue; }
        if (!S_ISREG(st.st_mode) || !(ends_ci(n, ".nsp") || !strcasecmp(n, "prod.keys"))) continue;
        if (g_fn == g_fcap) { g_fcap = g_fcap ? g_fcap * 2 : 64; g_fl = realloc(g_fl, g_fcap * sizeof *g_fl); }
        char rp[1024]; if (!realpath(p, rp)) snprintf(rp, sizeof rp, "%s", p);
        int dup = 0; for (int i = 0; i < g_fn; i++) if (!strcmp(g_fl[i].path, rp)) dup = 1;
        if (!dup) { snprintf(g_fl[g_fn].path, sizeof g_fl[g_fn].path, "%s", rp); g_fl[g_fn].size = st.st_size; g_fn++; }
    }
    closedir(d);
}
static void scan_all(void) {
    g_fn = 0; int budget = 400000; const char *h = getenv("HOME");
    const char *roots[] = { h, "/run/media", "/media", "/mnt", "/var/mnt" };
    for (unsigned i = 0; i < sizeof roots / sizeof *roots; i++) if (roots[i] && *roots[i]) scan_dir(roots[i], 6, &budget);
    LOG("launcher: preparar — %d archivos .nsp / prod.keys encontrados", g_fn);
}
static const char *base_of(const char *p) { const char *s = strrchr(p, '/'); return s ? s + 1 : p; }
static int contains_ci(const char *s, const char *w) { for (size_t n = strlen(w); *s; s++) if (!strncasecmp(s, w, n)) return 1; return 0; }
// Etapas: 0 base, 1 actualización, 2 DLC Reign of the Warlock, 3 claves, 4 destino. Lista de una etapa: los candidatos más probables primero
// Stages: 0 base, 1 update, 2 Reign of the Warlock DLC, 3 keys, 4 destination. List for one stage, likeliest first
enum { ST_BASE, ST_UPD, ST_DLC, ST_KEYS, ST_DEST };
static int g_ix[512], g_nix;
// Hay una extracción 1.0.34 (versión anterior del port) y aún no la 1.0.35: basta con la actualización, sin el juego base
// a 1.0.34 extraction (previous port version) exists and no 1.0.35 yet: the update alone is enough, no base game
static int g_skipbase;
static int g_upd;   // prepare_ui en modo «actualizar» (ver Actualizaciones más abajo) | prepare_ui in update mode
static int have_old_extraction(void) {
    const char *h = getenv("HOME"); char p[1024]; if (!h) return 0;
    snprintf(p, sizeof p, "%s/dm-work/data/switch/3.4.95035/Update/ExeFS/main", h); if (!access(p, R_OK)) return 0;
    snprintf(p, sizeof p, "%s/dm-work/data/switch/3.3.94012/Update/RomFS/data/build_manifest.psv", h); if (access(p, R_OK)) return 0;
    snprintf(p, sizeof p, "%s/dm-work/data/switch/3.3.94012/Update/ExeFS/main", h); return !access(p, R_OK);
}
static void stage_list(int stage, const char *const *chosen) {   // chosen: lo elegido en las etapas anteriores (no se repite) | earlier picks
    g_nix = 0;
    for (int i = 0; i < g_fn && g_nix < 512; i++) {
        const char *n = base_of(g_fl[i].path); int k = !strcasecmp(n, "prod.keys"), dup = 0;
        for (int j = 0; chosen && j < stage && j < ST_KEYS; j++) if (chosen[j] && !strcmp(g_fl[i].path, chosen[j])) dup = 1;
        if ((stage == ST_KEYS) != k || dup) continue;
        // 1.0.35.0 (v2293760) es la que vale; la 1.0.34.0 (v2228224) se reconoce como actualización pero va al final
        // 1.0.35.0 (v2293760) is the one that works; 1.0.34.0 (v2228224) is recognised as an update but goes last
        int cur = contains_ci(n, "v2293760") || contains_ci(n, "1.0.35"), old = contains_ci(n, "v2228224") || contains_ci(n, "1.0.34");
        int upd = cur || old || contains_ci(n, "update") || contains_ci(n, "[upd") || contains_ci(n, "0100726014352800");
        int dia = contains_ci(n, "diablo") || contains_ci(n, "0100726014352") || contains_ci(n, "0100726014353") || contains_ci(n, "d2r");
        // el DLC es un .nsp pequeño (~100 KB-1 MB) con 0100726014353001, «DLC» o «Warlock» en el nombre | the DLC is a small .nsp
        int dlc = (contains_ci(n, "0100726014353001") || contains_ci(n, "dlc") || contains_ci(n, "warlock") || contains_ci(n, "[aoc")) * 2 + (g_fl[i].size < (16LL << 20));
        g_fl[i].score = stage == ST_KEYS ? 0 : (stage == ST_DLC ? dlc * 4 : (stage == ST_UPD ? upd * 4 + cur * 4 - old * 6 : !upd * 4) - dlc * 4) + dia * 2;
        g_ix[g_nix++] = i;
    }
    for (int a = 1; a < g_nix; a++) for (int b = a; b > 0 && g_fl[g_ix[b]].score > g_fl[g_ix[b - 1]].score; b--) { int t = g_ix[b]; g_ix[b] = g_ix[b - 1]; g_ix[b - 1] = t; }
}
static void fmt_size(long long s, char *o, size_t n) { if (s >= (1LL << 30)) snprintf(o, n, "%.1f GB", s / 1073741824.0); else if (s >= (1 << 20)) snprintf(o, n, "%.0f MB", s / 1048576.0); else snprintf(o, n, "%lld KB", s / 1024); }
static void trunc_to(char *dst, size_t dn, const char *src, int maxch) {   // corta por caracteres (UTF-8) y pone «...» | cut by characters, add "..."
    int n = 0; const char *p = src; while (*p && n < maxch) { utf8_next(&p); n++; }
    size_t L = (size_t)(p - src); if (L >= dn) L = dn - 1; memcpy(dst, src, L); dst[L] = 0;
    if (*p && L + 4 < dn) strcat(dst, "...");
}

static const SDL_Color C_GOLD = {212, 162, 76, 255}, C_WHITE = {235, 228, 214, 255}, C_GREY = {150, 140, 128, 255}, C_DIM = {110, 100, 90, 255}, C_RED = {230, 90, 70, 255}, C_OK = {120, 200, 110, 255};
static void frame(SDL_Renderer *r, const char *title, const char *sub) {
    SDL_SetRenderDrawColor(r, 18, 10, 9, 255); SDL_RenderClear(r);
    SDL_SetRenderDrawColor(r, 60, 14, 12, 255); SDL_Rect band = {0, 0, LW, 112}; SDL_RenderFillRect(r, &band);
    text(r, title, 60, 30, 4, C_GOLD); if (sub) text(r, sub, 64, 80, 2, C_GREY);
}
enum { LIST_Y = 140, LIST_H = 34, LIST_N = 12 };
static void draw_pick(SDL_Renderer *r, int stage, int cur, int top) {
    static const char *const t_es[4] = { "1/5  Juego base (.nsp)", "2/5  Actualización 1.0.35.0 (.nsp)", "3/5  DLC Reign of the Warlock (.nsp)", "4/5  Tus claves (prod.keys)" };
    static const char *const t_en[4] = { "1/5  Base game (.nsp)", "2/5  Update 1.0.35.0 (.nsp)", "3/5  Reign of the Warlock DLC (.nsp)", "4/5  Your keys (prod.keys)" };
    static const char *const u_es[4] = { "", "1/4  Actualización 1.0.35.0 (.nsp)", "2/4  DLC Reign of the Warlock (.nsp)", "3/4  Tus claves (prod.keys)" };
    static const char *const u_en[4] = { "", "1/4  Update 1.0.35.0 (.nsp)", "2/4  Reign of the Warlock DLC (.nsp)", "3/4  Your keys (prod.keys)" };
    static const char *const a_es[4] = { "", "", "1/2  Tu DLC Reign of the Warlock (.nsp)", "2/2  Tus claves (prod.keys)" };
    static const char *const a_en[4] = { "", "", "1/2  Your Reign of the Warlock DLC (.nsp)", "2/2  Your keys (prod.keys)" };
    frame(r, g_upd ? (g_es ? a_es[stage] : a_en[stage]) : g_skipbase ? (g_es ? u_es[stage] : u_en[stage]) : (g_es ? t_es[stage] : t_en[stage]),
          stage == ST_DLC ? (g_es ? "El pase de la expansión (pequeño, título 0100726014353001): hace falta tenerla" : "The expansion pass (small, title 0100726014353001): you must own it")
          : g_skipbase ? (g_es ? "Actualizar tu 1.0.34 a la 1.0.35: no hace falta el juego base" : "Update your 1.0.34 to 1.0.35: the base game is not needed")
                     : (g_es ? "Preparar el juego a partir de tus archivos de Switch" : "Prepare the game from your own Switch files"));
    if (!g_nix) {
        text_wrap(r, g_es ? (stage == ST_KEYS ? "No encuentro ningún prod.keys. Cópialo a tu carpeta personal o a la tarjeta SD y vuelve a abrir."
                                        : "No encuentro archivos .nsp. Cópialos a tu carpeta personal o a la tarjeta SD y vuelve a abrir.")
                          : (stage == ST_KEYS ? "No prod.keys found. Copy it to your home folder or the SD card and open this again."
                                        : "No .nsp files found. Copy them to your home folder or the SD card and open this again."), 64, 180, LW - 128, 3, C_WHITE);
    }
    for (int i = 0; i < LIST_N && top + i < g_nix; i++) {
        const fent_t *f = &g_fl[g_ix[top + i]]; int y = LIST_Y + i * LIST_H, sel = top + i == cur;
        if (sel) { SDL_SetRenderDrawColor(r, 70, 30, 22, 255); SDL_Rect hl = {40, y - 6, LW - 80, LIST_H - 4}; SDL_RenderFillRect(r, &hl); }
        char nm[160], sz[32]; trunc_to(nm, sizeof nm, base_of(f->path), 62); fmt_size(f->size, sz, sizeof sz);
        text(r, nm, 64, y, 2, sel ? C_WHITE : C_GREY); text(r, sz, LW - 64 - text_w(sz, 2), y, 2, sel ? C_GOLD : C_DIM);
    }
    if (g_nix) { char d[1100], dd[200]; snprintf(d, sizeof d, "%s", g_fl[g_ix[cur]].path); char *s = strrchr(d, '/'); if (s) *s = 0; trunc_to(dd, sizeof dd, d, 74);
                 text(r, dd, 64, LIST_Y + LIST_N * LIST_H + 10, 2, C_DIM); }
    text(r, g_es ? "Arriba/abajo elegir   A aceptar   B atrás" : "Up/down select   A accept   B back", 64, LH - 34, 2, C_DIM);
    SDL_RenderPresent(r);
}
// Dónde instalar: memoria interna o una unidad montada en /run/media, /media, /mnt (SD, USB) con permiso de escritura.
// En ext4/btrfs/xfs/f2fs va todo (datos, paquete y partidas); en exFAT/FAT/NTFS solo los datos del juego (la app necesita enlaces de Linux para lo demás).
// Where to install: internal storage or a drive mounted under /run/media, /media, /mnt (SD, USB) that is writable.
// On ext4/btrfs/xfs/f2fs everything goes there; on exFAT/FAT/NTFS only the game data (the app needs Linux links for the rest).
typedef struct { char path[1024], fs[16]; long long freeb; int lfs; } dest_t;
static dest_t g_dst[16]; static int g_nd;
static long long free_bytes(const char *p) { struct statvfs v; return statvfs(p, &v) ? -1 : (long long)v.f_bavail * v.f_frsize; }
static void unesc(char *s) { char *o = s; for (; *s; s++) { if (s[0] == '\\' && s[1] >= '0' && s[1] <= '3' && s[2] && s[3]) { *o++ = (char)((s[1] - '0') * 64 + (s[2] - '0') * 8 + (s[3] - '0')); s += 3; } else *o++ = *s; } *o = 0; }
static void scan_dests(void) {
    const char *h = getenv("HOME"); g_nd = 0;
    snprintf(g_dst[0].path, sizeof g_dst[0].path, "interna"); g_dst[0].fs[0] = 0; g_dst[0].freeb = free_bytes(h ? h : "/"); g_dst[0].lfs = 1; g_nd = 1;
    const char *mf = getenv("DM_TEST_MOUNTS");   // pruebas: otra tabla de montajes | tests: another mount table
    FILE *f = fopen(mf && *mf ? mf : "/proc/self/mounts", "r"); if (!f) return;
    char line[2600];
    while (g_nd < 16 && fgets(line, sizeof line, f)) {
        char dev[512], mnt[1024], fs[64];
        if (sscanf(line, "%511s %1023s %63s", dev, mnt, fs) != 3) continue;
        unesc(mnt);
        if (strncmp(mnt, "/run/media/", 11) && strncmp(mnt, "/media/", 7) && strncmp(mnt, "/mnt/", 5) && strncmp(mnt, "/var/mnt/", 9)) continue;
        static const char *const okfs[] = { "ext2", "ext3", "ext4", "btrfs", "xfs", "f2fs", "exfat", "vfat", "ntfs", "ntfs3", "fuseblk", NULL };
        int good = 0, lfs = 0; for (int i = 0; okfs[i]; i++) if (!strcmp(fs, okfs[i])) { good = 1; lfs = i < 6; }
        if (!good || access(mnt, W_OK)) continue;
        int dup = 0; for (int i = 1; i < g_nd; i++) if (!strcmp(g_dst[i].path, mnt)) dup = 1;
        if (dup) continue;
        dest_t *d = &g_dst[g_nd++]; snprintf(d->path, sizeof d->path, "%s", mnt); snprintf(d->fs, sizeof d->fs, "%s", fs); d->freeb = free_bytes(mnt); d->lfs = lfs;
    }
    fclose(f);
    LOG("launcher: %d destinos posibles", g_nd);
}
// Archivos de configuración: ~/.config/vortex-inferno/<nombre>; si aún no existe y sí el de ~/.config/d2r-mobile (versiones anteriores sin migrar),
// se lee ese. AppRun migra la carpeta antes (migrar_nombre.sh) y deja d2r-mobile como enlace, así que normalmente ya es la nueva.
// Config files: ~/.config/vortex-inferno/<name>, falling back to ~/.config/d2r-mobile/<name> when only the old one exists.
static void cfg_file(char *o, size_t n, const char *name) {
    const char *h = getenv("HOME"); if (!h) h = "/tmp";
    snprintf(o, n, "%s/.config/vortex-inferno/%s", h, name); if (!access(o, F_OK)) return;
    char old[1100]; snprintf(old, sizeof old, "%s/.config/d2r-mobile/%s", h, name); if (!access(old, F_OK)) snprintf(o, n, "%s", old);
}
static void games_dir(char *o, size_t n) {   // ~/Games/VorteX-Inferno (o ~/Games/D2R si sigue sin migrar) | or ~/Games/D2R if not migrated
    const char *h = getenv("HOME"); if (!h) h = "";
    snprintf(o, n, "%s/Games/VorteX-Inferno", h); struct stat st; if (!stat(o, &st)) return;
    char old[1100]; snprintf(old, sizeof old, "%s/Games/D2R", h); if (!stat(old, &st) && S_ISDIR(st.st_mode)) snprintf(o, n, "%s", old);
}
static void cfg_dest(char *o, size_t n) {   // DESTINO de ~/.config/vortex-inferno/ubicacion, «interna» si no hay | DESTINO from the config, "interna" if none
    snprintf(o, n, "interna");
    char p[1100], line[1200]; cfg_file(p, sizeof p, "ubicacion"); FILE *f = fopen(p, "r"); if (!f) return;
    while (fgets(line, sizeof line, f)) { line[strcspn(line, "\r\n")] = 0; if (!strncmp(line, "DESTINO=", 8) && line[8]) snprintf(o, n, "%s", line + 8); }
    fclose(f);
}
static void dest_name(const char *path, char *o, size_t n) {
    if (!strcmp(path, "interna")) snprintf(o, n, "%s", g_es ? "Memoria interna" : "Internal storage");
    else { const char *b = strrchr(path, '/'); snprintf(o, n, "%s %s", g_es ? "Tarjeta / disco" : "Card / drive", b && b[1] ? b + 1 : path); }
}
static void draw_dest(SDL_Renderer *r, int cur, int move) {
    frame(r, move ? (g_es ? "Dónde está instalado" : "Where it is installed") : g_skipbase ? (g_es ? "4/4  Dónde instalarlo" : "4/4  Where to install it") : (g_es ? "5/5  Dónde instalarlo" : "5/5  Where to install it"),
          move ? (g_es ? "Elige otro sitio y se moverán los datos y tus partidas" : "Pick another place and the data and your saves will be moved")
               : (g_es ? "Hacen falta unos 20 GB libres" : "About 20 GB free are needed"));
    for (int i = 0; i < g_nd; i++) {
        int y = LIST_Y + i * LIST_H, sel = i == cur; char nm[200], sz[48], fr[32];
        if (sel) { SDL_SetRenderDrawColor(r, 70, 30, 22, 255); SDL_Rect hl = {40, y - 6, LW - 80, LIST_H - 4}; SDL_RenderFillRect(r, &hl); }
        dest_name(g_dst[i].path, nm, sizeof nm); fmt_size(g_dst[i].freeb < 0 ? 0 : g_dst[i].freeb, fr, sizeof fr);
        snprintf(sz, sizeof sz, g_es ? "%s libres" : "%s free", fr);
        int low = g_dst[i].freeb >= 0 && g_dst[i].freeb < 20LL * 1073741824;
        text(r, nm, 64, y, 2, sel ? C_WHITE : C_GREY); text(r, sz, LW - 64 - text_w(sz, 2), y, 2, low ? C_RED : sel ? C_GOLD : C_DIM);
    }
    const dest_t *d = &g_dst[cur]; char info[1300];
    if (!strcmp(d->path, "interna")) snprintf(info, sizeof info, "%s", g_es ? "Todo en ~/Games/VorteX-Inferno y ~/dm-work." : "Everything in ~/Games/VorteX-Inferno and ~/dm-work.");
    else if (d->lfs) snprintf(info, sizeof info, g_es ? "%s (%s): datos del juego, paquete y partidas en %s/VorteX-Inferno. La AppImage se queda en ~/Games/VorteX-Inferno."
                                                      : "%s (%s): game data, pack and saves in %s/VorteX-Inferno. The AppImage stays in ~/Games/VorteX-Inferno.", d->path, d->fs, d->path);
    else snprintf(info, sizeof info, g_es ? "%s (%s): aquí van los datos del juego (~9 GB, lo que más ocupa). Las partidas y el paquete se quedan en la memoria interna porque %s no admite los enlaces de Linux."
                                          : "%s (%s): the game data goes here (~9 GB, the largest part). Saves and the pack stay in internal storage because %s has no Linux links.", d->path, d->fs, d->fs);
    text_wrap(r, info, 64, LIST_Y + 8 * LIST_H, LW - 128, 2, C_GREY);
    text(r, g_es ? "Arriba/abajo elegir   A aceptar   B atrás" : "Up/down select   A accept   B back", 64, LH - 34, 2, C_DIM);
    SDL_RenderPresent(r);
}
static void draw_confirm(SDL_Renderer *r, const char *const sel[4], const char *dest, int move, int cur) {
    frame(r, move ? (g_es ? "Mover la instalación" : "Move the installation") : g_upd ? (g_es ? "Actualizar VorteX Inferno" : "Update VorteX Inferno") : (g_es ? "Preparar el juego" : "Prepare the game"), g_es ? "Revisa lo elegido" : "Check your choices");
    static const char *const l_es[5] = { "Juego base", "Actualización", "DLC Warlock", "Claves", "Destino" }, *const l_en[5] = { "Base game", "Update", "Warlock DLC", "Keys", "Destination" };
    for (int i = move ? ST_DEST : g_upd ? ST_DLC : 0; i < 5; i++) { char nm[200], dn[200];
        if (i == 0 && g_skipbase) snprintf(nm, sizeof nm, "%s", g_es ? "(no hace falta: se usa tu 1.0.34)" : "(not needed: your 1.0.34 is used)");
        else if (i < ST_DEST) trunc_to(nm, sizeof nm, base_of(sel[i]), 54); else { dest_name(dest, dn, sizeof dn); trunc_to(nm, sizeof nm, dn, 54); }
        int y = 150 + (move ? 0 : g_upd ? i - ST_DLC : i) * 44; text(r, g_es ? l_es[i] : l_en[i], 64, y, 3, C_GREY); text(r, nm, 420, y + 4, 2, C_WHITE); }
    text_wrap(r, move ? (g_es ? "Se mueven los datos del juego y tus partidas al nuevo sitio y se comprueba todo. Puede tardar bastante (son ~9 GB). Deja la consola enchufada."
                              : "The game data and your saves are moved to the new place and everything is checked. It can take a while (~9 GB). Keep the device plugged in.")
                      : g_upd ? (g_es ? "Antes de actualizar se comprueba una vez tu DLC Reign of the Warlock. Después se descarga la versión nueva, se rehace el paquete si hace falta y se comprueba todo. Tus partidas no se tocan."
                                      : "Your Reign of the Warlock DLC is checked once before updating. Then the new version is downloaded, the pack is rebuilt if needed and everything is checked. Your saves are not touched.")
                      : g_skipbase ? (g_es ? "Se reescribe solo lo que cambia (~0,7 GB) y se comprueba todo con la tabla de hashes de la actualización. Tu 1.0.34 no se toca. "
                                             "Deja la consola enchufada."
                                           : "Only what changed is written (~0.7 GB) and everything is checked against the update's hash table. Your 1.0.34 is left intact. "
                                             "Keep the device plugged in.")
                      : (g_es ? "Tarda de 30 a 60 minutos la primera vez y necesita internet (instala sus herramientas en un contenedor) y unos 20 GB libres en el destino. "
                        "Deja la consola enchufada. Tus archivos originales no se tocan."
                      : "It takes 30 to 60 minutes the first time and needs internet (it installs its tools in a container) and about 20 GB free at the destination. "
                        "Keep the device plugged in. Your original files are not changed."), 64, move ? 220 : 384, LW - 128, 2, C_GREY);
    int bw = 300, bh = 56, by = 520; const char *lp = g_es ? "EMPEZAR" : "START", *lq = g_es ? "CANCELAR" : "CANCEL";
    SDL_Rect bp = {LW / 2 - bw - 20, by, bw, bh}, bq = {LW / 2 + 20, by, bw, bh};
    SDL_SetRenderDrawColor(r, cur == 0 ? 150 : 80, cur == 0 ? 40 : 24, 24, 255); SDL_RenderFillRect(r, &bp);
    SDL_SetRenderDrawColor(r, cur == 1 ? 90 : 45, cur == 1 ? 80 : 40, cur == 1 ? 72 : 36, 255); SDL_RenderFillRect(r, &bq);
    text(r, lp, bp.x + (bw - text_w(lp, 4)) / 2, by + 12, 4, C_WHITE); text(r, lq, bq.x + (bw - text_w(lq, 4)) / 2, by + 12, 4, C_WHITE);
    text(r, g_es ? "Izq/der elegir   A aceptar   B atrás" : "Left/right select   A accept   B back", 64, LH - 34, 2, C_DIM);
    SDL_RenderPresent(r);
}
// Salida de run.sh: últimas líneas (sin colores ANSI ni texto fuera de Latin-1) y el último «Paso …» | run.sh output: last lines and the last "Paso" line
#define RING 13
static char g_ring[RING][160]; static int g_rn; static char g_step[160];
static void push_line(const char *s) {
    char o[160]; size_t k = 0; int alnum = 0;
    for (const unsigned char *p = (const unsigned char *)s; *p && k + 3 < sizeof o; ) {
        if (*p == 0x1b) { p++; if (*p == '[') { p++; while (*p && !(*p >= '@' && *p <= '~')) p++; if (*p) p++; } continue; }
        if (*p < 0x80) { if (*p >= ' ') { o[k++] = (char)*p; if ((*p >= '0' && *p <= '9') || ((*p | 0x20) >= 'a' && (*p | 0x20) <= 'z')) alnum++; } p++; continue; }
        int len = *p >= 0xF0 ? 4 : *p >= 0xE0 ? 3 : 2, cp = len == 2 ? (*p & 0x1F) << 6 | (p[1] & 0x3F) : 0x10000;
        if (cp >= 0xA0 && cp < 0x100) { memcpy(o + k, p, 2); k += 2; }
        else if (len == 3 && p[0] == 0xE2 && p[1] == 0x9C && (p[2] == 0x94 || p[2] == 0x98)) o[k++] = p[2] == 0x94 ? '+' : 'x';   // ✔ ✘
        else if (len == 3 && p[0] == 0xE2 && p[1] == 0x80 && p[2] == 0x94) o[k++] = '-';   // —
        for (int i = 0; i < len && *p; i++) p++;
    }
    o[k] = 0; while (k && o[k - 1] == ' ') o[--k] = 0;
    if (alnum < 3) return;
    if (strstr(o, "Paso ")) { const char *q = strstr(o, "Paso "); snprintf(g_step, sizeof g_step, "%s", q); }
    if (g_rn == RING) { memmove(g_ring[0], g_ring[1], sizeof g_ring[0] * (RING - 1)); g_rn--; }
    snprintf(g_ring[g_rn++], sizeof g_ring[0], "%s", o);
}
static int g_refresh;   // prepare_ui modo 2: rehaciendo el paquete por cambio de versión | refreshing the pack
static void draw_run(SDL_Renderer *r, int state, Uint32 t0, int cancel_armed) {   // state 0 en marcha, 1 listo, 2 error | 0 running, 1 done, 2 failed
    frame(r, state == 1 ? (g_es ? "¡Hecho!" : "Done!") : state == 2 ? (g_es ? "Algo ha fallado" : "Something failed") : (g_es ? "Trabajando..." : "Working..."),
          g_refresh && state == 0 ? (g_es ? "Versión nueva: se rehace el paquete del juego, sin pedir tus archivos"
                                       : "New version: rebuilding the game pack, no need to pick your files")
                    : g_es ? "No apagues la consola ni cierres esta ventana" : "Do not turn off the device or close this window");
    unsigned s = (SDL_GetTicks() - t0) / 1000; char tm[64]; snprintf(tm, sizeof tm, "%u:%02u", s / 60, s % 60);
    char st[200]; trunc_to(st, sizeof st, *g_step ? g_step : (g_es ? "Empezando" : "Starting"), 39);
    text(r, st, 64, 136, 3, state == 2 ? C_RED : state == 1 ? C_OK : C_WHITE); text(r, tm, LW - 64 - text_w(tm, 3), 136, 3, C_GOLD);
    for (int i = 0; i < g_rn; i++) { char l[160]; trunc_to(l, sizeof l, g_ring[i], 74); text(r, l, 64, 190 + i * 30, 2, i == g_rn - 1 ? C_GREY : C_DIM); }
    const char *ft = state == 1 ? (g_es ? "A jugar" : "A play") : state == 2 ? (g_es ? "Registro completo: ~/vortex-inferno-run.log      B salir" : "Full log: ~/vortex-inferno-run.log      B quit")
                   : cancel_armed ? (g_es ? "Pulsa B otra vez para cancelar" : "Press B again to cancel") : (g_es ? "B dos veces: cancelar" : "B twice: cancel");
    text(r, ft, 64, LH - 34, 2, cancel_armed ? C_RED : C_DIM);
    SDL_RenderPresent(r);
}
static void shot(SDL_Renderer *r, const char *path) {
    int ww = 0, wh = 0; SDL_GetRendererOutputSize(r, &ww, &wh);
    SDL_Surface *ss = SDL_CreateRGBSurfaceWithFormat(0, ww, wh, 32, SDL_PIXELFORMAT_ARGB8888);
    if (ss && !SDL_RenderReadPixels(r, NULL, SDL_PIXELFORMAT_ARGB8888, ss->pixels, ss->pitch)) SDL_SaveBMP(ss, path);
    if (ss) SDL_FreeSurface(ss);
}
// Botones del mando / teclado → acción: 1 arriba 2 abajo 3 izq 4 der 5 A 6 B 7 Start; 9 salir de la ventana | controller/keyboard → action
static int ui_action(SDL_Event *e, int *stick, Uint32 *stick_t) {
    switch (e->type) {
    case SDL_QUIT: return 9;
    case SDL_CONTROLLERBUTTONDOWN:
        switch (e->cbutton.button) { case SDL_CONTROLLER_BUTTON_DPAD_UP: return 1; case SDL_CONTROLLER_BUTTON_DPAD_DOWN: return 2;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: return 3; case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: return 4; case SDL_CONTROLLER_BUTTON_A: return 5;
        case SDL_CONTROLLER_BUTTON_B: return 6; case SDL_CONTROLLER_BUTTON_START: return 7; } return 0;
    case SDL_CONTROLLERAXISMOTION:
        if (e->caxis.axis == SDL_CONTROLLER_AXIS_LEFTY || e->caxis.axis == SDL_CONTROLLER_AXIS_LEFTX) {
            int v = e->caxis.value, s = v > 20000 ? 1 : v < -20000 ? -1 : 0, ax = e->caxis.axis == SDL_CONTROLLER_AXIS_LEFTY ? 1 : 2;
            if (!s) { if (*stick == ax || *stick == -ax) *stick = 0; return 0; }
            if (*stick == s * ax && SDL_GetTicks() - *stick_t < 200) return 0;
            *stick = s * ax; *stick_t = SDL_GetTicks(); return ax == 1 ? (s < 0 ? 1 : 2) : (s < 0 ? 3 : 4);
        } return 0;
    case SDL_KEYDOWN:
        switch (e->key.keysym.sym) { case SDLK_UP: return 1; case SDLK_DOWN: return 2; case SDLK_LEFT: return 3; case SDLK_RIGHT: return 4;
        case SDLK_RETURN: case SDLK_SPACE: return 5; case SDLK_ESCAPE: case SDLK_BACKSPACE: return 6; } return 0;
    }
    return 0;
}
static int pack_ok(const char *home) { char p[1300]; snprintf(p, sizeof p, "%s/dm/pack_info.txt", home); return access(p, R_OK) == 0; }
// ¿El overlay del paquete es el que espera esta versión? Si se cambia la AppImage a mano (sin pasar por «Actualizar») y el código nuevo
// trae cambios de interfaz o textos, el juego lo rechazaría («Overlay no válido»): el launcher lo detecta y rehace solo el paquete
// (el instalador que va dentro reutiliza la extracción; no pide los .nsp). | Does the pack overlay match this build? If not, refresh the pack.
#include "../android/overlay_validate.h"
#include "dm_overlay_contract.h"
static int overlay_ok(const char *home) {
    char p[1300], why[256]; snprintf(p, sizeof p, "%s/dm/overlay", home);
    dm_overlay_result ov = dm_overlay_validate(p, DM_OVERLAY_SOURCE_SHA256, why, sizeof why);
    if (ov != DM_OVERLAY_OK) LOG("launcher: el overlay del paquete no es el de esta versión (%d: %s): hay que rehacer el paquete", ov, why);
    return ov == DM_OVERLAY_OK;
}
static const char *bundled_runsh(void) {
    static char p[1100]; const char *e = getenv("DM_RUNSH"); if (e && *e) return access(e, R_OK) ? NULL : e;
    const char *ad = getenv("APPDIR"); if (!ad || !*ad) return NULL;
    snprintf(p, sizeof p, "%s/usr/share/vortex-inferno/run.sh", ad); if (!access(p, R_OK)) return p;
    snprintf(p, sizeof p, "%s/usr/share/d2r-mobile/run.sh", ad); return access(p, R_OK) ? NULL : p;   // AppImage de versiones anteriores | older AppImages
}
// Devuelve 0 = salir. Si sale bien, abre la AppImage instalada (no vuelve) | returns 0 = quit; on success it execs the installed AppImage
// ---- Actualizaciones | Updates ----
// Al abrir, un hilo pregunta a GitHub por la última release (curl del sistema, 6 s como mucho; sin internet no pasa nada). Si su etiqueta
// vX.Y.Z es mayor que DM_VORTEX_VERSION y trae la AppImage (*.AppImage), se ofrece actualizar: se descarga en ~/Games/VorteX-Inferno/.actualizacion
// y se ejecuta el instalador que lleva DENTRO (regenera el paquete si hace falta, lo comprueba e instala). Sin AppImage: abrir la página.
// Las releases se publican con dm/linux/tools/publish_release.sh. DM_UPDATE_API=<url> otra API (pruebas); DM_NO_UPDATE=1 no mirar.
// On start a thread asks GitHub for the latest release; if its tag is newer than DM_VORTEX_VERSION and it carries the AppImage,
// the player is offered the update: the AppImage is downloaded and the installer inside it runs (pack regenerated if needed).
#define UPD_API "https://api.github.com/repos/RedVorteX-TV/VorteX-Inferno/releases/latest"
#define YT_URL "https://www.youtube.com/@RedVorteX-TV"
static char g_upd_tag[32], g_upd_ai[600], g_upd_page[600]; static SDL_atomic_t g_upd_done;
static int ver_cmp(const char *a, const char *b) {   // «1.2.3» con o sin «v» | with or without "v"
    if (*a == 'v' || *a == 'V') a++; if (*b == 'v' || *b == 'V') b++;
    for (int i = 0; i < 4; i++) { char *ea, *eb; long x = strtol(a, &ea, 10), y = strtol(b, &eb, 10); if (x != y) return x < y ? -1 : 1;
        a = *ea == '.' ? ea + 1 : ea; b = *eb == '.' ? eb + 1 : eb; }
    return 0;
}
static const char *json_str(const char *j, const char *key, char *o, size_t n) {   // valor de cadena de "key" (sin escapes); devuelve dónde seguir
    char k[64]; snprintf(k, sizeof k, "\"%s\"", key); const char *p = strstr(j, k); if (!p) return NULL;
    p += strlen(k); while (*p == ' ' || *p == ':' || *p == '\t' || *p == '\n' || *p == '\r') p++; if (*p != '"') return NULL; p++;
    size_t i = 0; while (*p && *p != '"' && i + 1 < n) o[i++] = *p++; o[i] = 0; return p;
}
static int url_ok(const char *u) { if (strncmp(u, "https://", 8) && strncmp(u, "http://127.0.0.1", 16)) return 0; for (; *u; u++) if (*u == '\'' || *u == '\\' || *u <= ' ') return 0; return 1; }
// Caché de la última comprobación: como mucho una consulta cada 6 h (igual que Android, UpdateCheck.java); el aviso sale al instante
// con lo guardado. ~/.config/vortex-inferno/actualizacion: checked=<epoch>, tag=, ai=, page=
// Cache of the last check: at most one request every 6 h (as on Android); the notice shows at once from what was saved.
static void upd_cache_path(char *o, size_t n) { cfg_file(o, n, "actualizacion"); }
static void upd_take(const char *tag, const char *ai, const char *page) {   // si es más nueva que la mía, queda para el aviso
    if (!*tag || ver_cmp(tag, DM_VORTEX_VERSION) <= 0) return;
    snprintf(g_upd_ai, sizeof g_upd_ai, "%s", ai); snprintf(g_upd_page, sizeof g_upd_page, "%s", page);
    snprintf(g_upd_tag, sizeof g_upd_tag, "%s", tag);
}
static int upd_thread(void *arg) {
    (void)arg; const char *api = getenv("DM_UPDATE_API"), *force = getenv("DM_UPDATE_FORCE"); int test_api = api && *api; if (!test_api) api = UPD_API;
    char cp[1100], line[800], tag[32] = "", ai[600] = "", page[600] = ""; long checked = 0; upd_cache_path(cp, sizeof cp);
    FILE *cf = test_api ? NULL : fopen(cp, "r");   // con DM_UPDATE_API (pruebas) no se usa la caché | tests skip the cache
    if (cf) { while (fgets(line, sizeof line, cf)) { line[strcspn(line, "\r\n")] = 0; char *v = strchr(line, '='); if (!v) continue; *v++ = 0;
                  if (!strcmp(line, "checked")) checked = atol(v); else if (!strcmp(line, "tag")) snprintf(tag, sizeof tag, "%s", v);
                  else if (!strcmp(line, "ai")) snprintf(ai, sizeof ai, "%s", v);
                  else if (!strcmp(line, "page")) snprintf(page, sizeof page, "%s", v); }
              fclose(cf); }
    long now = (long)time(NULL);
    if (checked && now - checked < 6 * 3600 && now >= checked && !(force && *force == '1')) {
        upd_take(tag, ai, page); LOG("launcher: actualizaciones — comprobado hace %ld min (última %s)", (now - checked) / 60, *tag ? tag : "-");
        SDL_AtomicSet(&g_upd_done, 1); return 0; }
    if (url_ok(api)) {
        char cmd[1000]; snprintf(cmd, sizeof cmd, "env -u LD_LIBRARY_PATH -u LD_PRELOAD curl -sSL --max-time 8 -H 'Accept: application/vnd.github+json' "
                                                  "-A 'VorteX-Inferno-linux/%s' -w '\\n@@HTTP %%{http_code}' '%s' 2>/dev/null", DM_VORTEX_VERSION, api);
        FILE *f = popen(cmd, "r"); static char b[1 << 20]; size_t n = 0;
        if (f) { size_t k; while (n < sizeof b - 1 && (k = fread(b + n, 1, sizeof b - 1 - n, f)) > 0) n += k; pclose(f); } b[n] = 0;
        char *hc = strstr(b, "\n@@HTTP "); int code = hc ? atoi(hc + 8) : 0; if (hc) *hc = 0;
        tag[0] = ai[0] = page[0] = 0;
        if (code == 200 && json_str(b, "tag_name", tag, sizeof tag) && !strstr(b, "\"draft\":true") && !strstr(b, "\"draft\": true") && !strstr(b, "\"prerelease\":true") && !strstr(b, "\"prerelease\": true")) {
            char u[600]; const char *p = b;
            json_str(b, "html_url", page, sizeof page); if (!url_ok(page)) page[0] = 0;
            while ((p = json_str(p, "browser_download_url", u, sizeof u))) {   // el primer .AppImage y el primer .sh | the first .AppImage and the first .sh
                if (!url_ok(u)) continue;
                if (!*ai && ends_ci(u, ".AppImage")) snprintf(ai, sizeof ai, "%s", u); }
            if (!*page) snprintf(page, sizeof page, "https://github.com/RedVorteX-TV/VorteX-Inferno/releases");
            upd_take(tag, ai, page);
            LOG("launcher: actualizaciones — última %s, tengo %s%s", tag, DM_VORTEX_VERSION, g_upd_tag[0] ? (*ai ? ": hay versión nueva" : ": nueva, sin archivos de Linux (se ofrece la página)") : "");
        } else if (code) LOG("launcher: actualizaciones — GitHub responde %d (repositorio privado o sin releases): nada que avisar", code);
        else LOG("launcher: actualizaciones — sin respuesta (sin internet): se reintenta la próxima vez");
        if (code && !test_api) {   // respuesta de GitHub (aunque sea 404): no volver a preguntar en 6 h | a GitHub answer: don't ask again for 6 h
            char dir[1100]; snprintf(dir, sizeof dir, "%s", cp); char *sl = strrchr(dir, '/'); if (sl) *sl = 0;
            for (char *q = dir + 1; *q; q++) if (*q == '/') { *q = 0; mkdir(dir, 0755); *q = '/'; } mkdir(dir, 0755);
            FILE *o = fopen(cp, "w"); if (o) { fprintf(o, "checked=%ld\ntag=%s\nai=%s\npage=%s\n", now, tag, ai, page); fclose(o); } }
    }
    SDL_AtomicSet(&g_upd_done, 1); return 0;
}
static void open_url(const char *u) {   // navegador del sistema; doble fork para no dejar zombis | system browser; double fork, no zombies
    LOG("launcher: abro %s", u); pid_t p = fork();
    if (p == 0) { if (fork() == 0) { setsid(); unsetenv("LD_LIBRARY_PATH"); unsetenv("LD_PRELOAD"); int nul = open("/dev/null", O_RDWR);
                                     if (nul >= 0) { dup2(nul, 0); dup2(nul, 1); dup2(nul, 2); } execlp("xdg-open", "xdg-open", u, (char *)NULL); _exit(127); }
                  _exit(0); }
    if (p > 0) waitpid(p, NULL, 0);
}
// DLC comprobado, o juego ya extraído (instalación de antes de la comprobación: run.sh lo da por bueno) | DLC checked, or game already extracted
static int dlc_ok(void) { const char *h = getenv("HOME"); char p[1100]; snprintf(p, sizeof p, "%s/dm-work/data/switch/3.4.95035/dlc-warlock.ok", h ? h : ""); if (!access(p, R_OK)) return 1;
    snprintf(p, sizeof p, "%s/dm-work/data/switch/3.4.95035/Update/ExeFS/main", h ? h : ""); return !access(p, R_OK); }
static int prepare_ui(SDL_Renderer *r, SDL_Window *w, const char *runsh, int move);
// 1 = instalar la actualización aquí; 0 = ahora no (o se abrió la página de la release) | 1 = install here; 0 = not now (or page opened)
static int upd_dialog(SDL_Renderer *r) {
    const char *test = getenv("DM_PREP_TEST"); int stick = 0; Uint32 st = 0, can = g_upd_ai[0] != 0;
    const char *tg = g_upd_tag + (g_upd_tag[0] == 'v' || g_upd_tag[0] == 'V');
    for (int c = 0;;) {
        char t[120]; snprintf(t, sizeof t, g_es ? "Nueva versión disponible: %s (tienes %s)" : "New version available: %s (you have %s)", tg, DM_VORTEX_VERSION);
        frame(r, g_es ? "VorteX Inferno" : "VorteX Inferno", NULL); text_wrap(r, t, 64, 150, LW - 128, 3, C_GOLD);
        text_wrap(r, g_es ? "Para jugar en multijugador todos necesitáis la misma versión. Tus partidas y el juego preparado se conservan al actualizar."
                          : "Multiplayer needs everyone on the same version. Your saves and the prepared game are kept when updating.", 64, 230, LW - 128, 3, C_WHITE);
        text_wrap(r, can ? (g_es ? "Se descarga la versión nueva (unos 30 MB), se rehace el paquete del juego si hace falta y se comprueba todo antes de instalarla."
                                 : "The new version is downloaded (about 30 MB), the game pack is rebuilt if needed and everything is checked before installing it.")
                         : (g_es ? "Esta versión no trae aún los archivos de Linux: se abre su página de descarga en el navegador."
                                 : "This release has no Linux files yet: its download page opens in the browser."), 64, 360, LW - 128, 2, C_GREY);
        int bw = 420, bh = 56, by = 520; const char *lp = can ? (g_es ? "ACTUALIZAR" : "UPDATE") : (g_es ? "ABRIR PÁGINA" : "OPEN PAGE"), *lq = g_es ? "AHORA NO" : "NOT NOW";
        SDL_Rect bp = {LW / 2 - bw - 20, by, bw, bh}, bq = {LW / 2 + 20, by, bw, bh};
        SDL_SetRenderDrawColor(r, c == 0 ? 150 : 80, c == 0 ? 40 : 24, 24, 255); SDL_RenderFillRect(r, &bp);
        SDL_SetRenderDrawColor(r, c == 1 ? 90 : 45, c == 1 ? 80 : 40, c == 1 ? 72 : 36, 255); SDL_RenderFillRect(r, &bq);
        text(r, lp, bp.x + (bw - text_w(lp, 4)) / 2, by + 12, 4, C_WHITE); text(r, lq, bq.x + (bw - text_w(lq, 4)) / 2, by + 12, 4, C_WHITE);
        text(r, g_es ? "Izq/der elegir   A aceptar   B ahora no" : "Left/right select   A accept   B not now", 64, LH - 34, 2, C_DIM);
        SDL_RenderPresent(r);
        int a = 0;
        if (test && *test == '1') a = 5;
        else { SDL_Event e; if (!SDL_WaitEventTimeout(&e, 200)) continue; a = ui_action(&e, &stick, &st); }
        if (a == 9) return -1;   // cerrar la ventana / SIGTERM: salir del todo | window closed / SIGTERM: quit
        if (a == 6) return 0; if (a == 3 || a == 4) { c ^= 1; continue; }
        if (a == 5 || a == 7) { if (c == 1) return 0; if (can) return 1; open_url(g_upd_page); return 0; }
    }
}
static int prepare_ui(SDL_Renderer *r, SDL_Window *w, const char *runsh, int move) {
    (void)w; const char *test = getenv("DM_PREP_TEST"), *shotp = getenv("DM_LAUNCHER_SHOT");   // pruebas: elige solo, empieza solo y captura | tests
    int autot = test && *test == '1';
    frame(r, g_es ? "Buscando..." : "Looking...", NULL); SDL_RenderPresent(r);
    int need_dlc = g_upd && !dlc_ok();   // actualizar: el instalador nuevo exige el DLC comprobado una vez | update: the DLC must have been checked once
    if (!move && (!g_upd || need_dlc)) scan_all();
    g_skipbase = !move && !g_upd && have_old_extraction();
    if (g_skipbase)   // si está a mano su .nsp 1.0.34 se usa de referencia (si no, la tabla que va con el port) | the 1.0.34 .nsp, if present
        for (int i = 0; i < g_fn; i++) { const char *n = base_of(g_fl[i].path);
            if (contains_ci(n, ".nsp") && (contains_ci(n, "v2228224") || contains_ci(n, "1.0.34"))) { setenv("VORTEX_OLDNSP", g_fl[i].path, 1); break; } }
    scan_dests(); char cfgd[1024]; cfg_dest(cfgd, sizeof cfgd);
    const char *sel[4] = { NULL, NULL, NULL, NULL }; int stage = move ? ST_DEST : ST_BASE, cur = 0, top = 0, stick = 0; Uint32 stick_t = 0;
    if (g_upd) { sel[0] = sel[1] = "-"; stage = need_dlc ? ST_DLC : ST_DEST; if (need_dlc) stage_list(stage, sel); }
    else if (!move && g_skipbase) { sel[0] = "-"; stage = ST_UPD; stage_list(stage, sel); }
    else if (!move) stage_list(ST_BASE, sel);
    int dcur = 0; for (int i = 0; i < g_nd; i++) if (!strcmp(g_dst[i].path, cfgd)) dcur = i;
    for (;;) {   // elegir los cuatro archivos y el destino | pick the four files and the destination
        if (stage == ST_DEST && (g_upd || move == 2)) break;   // actualizar / rehacer el paquete: el mismo sitio de siempre | update / pack refresh: same place as now
        if (stage == ST_DEST) {
            draw_dest(r, dcur, move);
            { const char *ms = getenv("DM_PREP_SHOT"); if (ms && *ms && move) { shot(r, ms); return 0; } }   // pruebas | tests
            int a = autot ? 5 : 0;
            if (!autot) { SDL_Event e; if (!SDL_WaitEventTimeout(&e, 100)) continue; a = ui_action(&e, &stick, &stick_t); }
            if (a == 9) return 0;
            if (a == 1 && dcur > 0) dcur--; else if (a == 2 && dcur + 1 < g_nd) dcur++;
            else if (a == 5) break;
            else if (a == 6) { if (move) return 0; stage = ST_KEYS; stage_list(stage, sel); cur = top = 0; }
            continue;
        }
        if (top > cur) top = cur; if (cur >= top + LIST_N) top = cur - LIST_N + 1;
        draw_pick(r, stage, cur, top);
        if (shotp && *shotp && !autot) { shot(r, shotp); return 0; }
        int a = 0;
        if (autot) a = g_nix ? 5 : 9;
        else { SDL_Event e; if (!SDL_WaitEventTimeout(&e, 100)) continue; a = ui_action(&e, &stick, &stick_t); }
        if (a == 9) return 0;
        if (a == 1 && cur > 0) cur--; else if (a == 2 && cur + 1 < g_nix) cur++;
        else if (a == 5 && g_nix) { sel[stage] = g_fl[g_ix[cur]].path; stage++; cur = top = 0; if (stage < ST_DEST) stage_list(stage, sel); }
        else if (a == 6) { if (stage == ST_BASE || (stage == ST_UPD && g_skipbase) || (stage == ST_DLC && g_upd)) return 0; stage--; stage_list(stage, sel); cur = top = 0; }
    }
    const char *dest = move == 2 ? cfgd : g_dst[dcur].path;
    if (move == 1 && !strcmp(dest, cfgd)) return 0;   // mismo sitio: nada que hacer | same place: nothing to do
    g_refresh = move == 2;
    if ((g_upd && !need_dlc) || move == 2) goto run;   // ya se confirmó en el aviso / rehacer el paquete | already confirmed / pack refresh
    for (int c = 0;;) {   // confirmar | confirm
        draw_confirm(r, sel, dest, move, c);
        int a = autot ? 5 : 0;
        if (!autot) { SDL_Event e; if (!SDL_WaitEventTimeout(&e, 100)) continue; a = ui_action(&e, &stick, &stick_t); }
        if (a == 9) return 0;
        if (a == 3 || a == 4) c ^= 1;
        else if (a == 6 || (a == 5 && c == 1)) return 0;
        else if (a == 5 || a == 7) break;
    }
run:
    LOG("launcher: %s — %s | %s | %s | %s → %s", move == 2 ? "rehacer el paquete" : move ? "mover" : g_upd ? "actualizar" : "preparar", sel[0] ? sel[0] : "-", sel[1] ? sel[1] : "-", sel[2] ? sel[2] : "-", sel[3] ? sel[3] : "-", dest);
    char darg[1100]; snprintf(darg, sizeof darg, "--destino=%s", dest);
    int pfd[2]; if (pipe(pfd)) { LOG("launcher: pipe falló"); return 0; }
    pid_t pid = fork();
    if (pid == 0) {
        setpgid(0, 0); int nul = open("/dev/null", O_RDONLY); if (nul >= 0) dup2(nul, 0);
        dup2(pfd[1], 1); dup2(pfd[1], 2); close(pfd[0]); close(pfd[1]);
        for (int fd = 3; fd < 1024; fd++) close(fd);
        setenv("VORTEX_UI", "1", 1); const char *ai = getenv("APPIMAGE"); if (ai && *ai) setenv("VORTEX_APPIMAGE", ai, 1);
        unsetenv("LD_LIBRARY_PATH"); unsetenv("LD_PRELOAD");   // lo que la AppImage pone para sí no debe llegar a podman / distrobox
        if (g_upd) {   // descargar la release y ejecutar SU instalador con SU AppImage | download the release and run ITS installer with ITS AppImage
            // Solo se descarga la AppImage: su instalador va dentro (usr/share/vortex-inferno/run.sh; usr/share/d2r-mobile/run.sh en las de antes) y se saca de ella,
            // así son siempre de la misma versión
            // Only the AppImage is downloaded: its installer is inside it and is taken from there, so both always match
            static const char sc[] =
                "d=$1; ai=$2; shift 2; rm -rf \"$d\"; mkdir -p \"$d\" || exit 1; A=\"$d/vortex-inferno-nueva-aarch64.AppImage\"\n"
                "echo \"Paso 0/6 — descargando la versión nueva\"\n"
                "curl -fL --retry 2 --connect-timeout 15 -o \"$A.part\" \"$ai\" && mv -f \"$A.part\" \"$A\" || { echo 'ERROR: no pude descargar la AppImage'; exit 1; }\n"
                "chmod +x \"$A\" && (cd \"$d\" && \"$A\" --appimage-extract usr/share/vortex-inferno/run.sh > /dev/null) || { echo 'ERROR: no pude abrir la AppImage descargada'; exit 1; }\n"
                "R=\"$d/squashfs-root/usr/share/vortex-inferno/run.sh\"\n"
                "[ -f \"$R\" ] || { (cd \"$d\" && \"$A\" --appimage-extract usr/share/d2r-mobile/run.sh > /dev/null); R=\"$d/squashfs-root/usr/share/d2r-mobile/run.sh\"; }\n"
                "grep -aq '^__PAYLOAD_BELOW__$' \"$R\" 2>/dev/null || { echo 'ERROR: la AppImage descargada no lleva su instalador'; exit 1; }\n"
                "export VORTEX_APPIMAGE=\"$A\"; bash \"$R\" \"$@\"; rc=$?\n"
                "[ $rc -eq 0 ] && rm -rf \"$d\"; exit $rc\n";
            char gd[1024], dd[1100]; games_dir(gd, sizeof gd); snprintf(dd, sizeof dd, "%s/.actualizacion/%s", gd, g_upd_tag);
            if (need_dlc) execl("/bin/bash", "bash", "-c", sc, "actualizar", dd, g_upd_ai, darg, sel[2], sel[3], (char *)NULL);
            else execl("/bin/bash", "bash", "-c", sc, "actualizar", dd, g_upd_ai, darg, (char *)NULL);
        }
        else if (move) execl("/bin/bash", "bash", runsh, darg, (char *)NULL);
        else execl("/bin/bash", "bash", runsh, darg, sel[0], sel[1], sel[2], sel[3], (char *)NULL);   // run.sh reconoce cada .nsp por dentro | run.sh identifies each .nsp by its contents
        _exit(127);
    }
    close(pfd[1]); if (pid < 0) { close(pfd[0]); LOG("launcher: fork falló"); return 0; }
    fcntl(pfd[0], F_SETFL, fcntl(pfd[0], F_GETFL) | O_NONBLOCK);
    Uint32 t0 = SDL_GetTicks(), armed = 0; int state = 0, status = 0; char acc[4096]; size_t an = 0; g_rn = 0; g_step[0] = 0;
    while (state == 0) {
        char b[2048]; ssize_t n;
        while ((n = read(pfd[0], b, sizeof b)) > 0) for (ssize_t i = 0; i < n; i++) {
            if (b[i] == '\n' || b[i] == '\r' || an == sizeof acc - 1) { acc[an] = 0; if (an) push_line(acc); an = 0; } else acc[an++] = b[i]; }
        if (waitpid(pid, &status, WNOHANG) == pid) {
            while ((n = read(pfd[0], b, sizeof b)) > 0) for (ssize_t i = 0; i < n; i++) { if (b[i] == '\n' || an == sizeof acc - 1) { acc[an] = 0; if (an) push_line(acc); an = 0; } else acc[an++] = b[i]; }
            if (an) { acc[an] = 0; push_line(acc); }
            state = WIFEXITED(status) && WEXITSTATUS(status) == 0 ? 1 : 2;
            LOG("launcher: preparar — run.sh terminó (%s, estado %d)", state == 1 ? "bien" : "con error", status);
            break;
        }
        if (armed && SDL_GetTicks() - armed > 3000) armed = 0;
        draw_run(r, 0, t0, armed != 0);
        SDL_Event e; while (SDL_PollEvent(&e)) { int a = ui_action(&e, &stick, &stick_t);
            if (a == 9 || (a == 6 && armed)) { kill(-pid, SIGTERM); push_line(g_es ? "Cancelado" : "Cancelled"); armed = 0; }
            else if (a == 6) armed = SDL_GetTicks(); }
        SDL_Delay(100);
    }
    close(pfd[0]);
    for (;;) {
        draw_run(r, state, t0, 0);
        if (autot) { if (shotp && *shotp) shot(r, shotp); return 0; }
        SDL_Event e; if (!SDL_WaitEventTimeout(&e, 500)) continue; int a = ui_action(&e, &stick, &stick_t);
        if (a == 9 || a == 6) return 0;
        if ((a == 5 || a == 7) && state == 1) break;
    }
    char gd[1024], ai[1100]; games_dir(gd, sizeof gd); snprintf(ai, sizeof ai, "%s/vortex-inferno.AppImage", gd);
    if (access(ai, X_OK)) snprintf(ai, sizeof ai, "%s/d2r-vortex.AppImage", gd);   // nombre anterior (D2R Vortex) | previous name
    if (access(ai, X_OK)) snprintf(ai, sizeof ai, "%s/D2RMobile.AppImage", gd);   // nombre de versiones anteriores | older name
    LOG("launcher: preparar — abro %s", ai);
    SDL_DestroyRenderer(r); SDL_DestroyWindow(w); SDL_Quit();
    unsetenv("DM_HOME"); execl(ai, ai, (char *)NULL);
    LOG("【红】launcher: no puedo abrir %s (errno %d)", ai, errno); return 0;
}


// ---- Partidas: exportar / importar (Y en el launcher) | Saves: export / import (Y in the launcher) ----
// Copias compatibles con las de Android (save_transfer.c). Exportar: a «D2R Partidas/save-export/<fecha-hora>» en la memoria interna o en la SD.
// Importar: busca carpetas con partidas (copias exportadas aquí o en Android, o una carpeta suelta con personajes) y añade lo que falte.
// Backups compatible with Android's. Export to "D2R Partidas/save-export/<date-time>" on internal storage or the SD; import looks for folders with
// saves (exported here or on Android, or a plain folder with characters) and adds what is missing.
typedef struct { char path[1024]; int chars; time_t mt; } savecand_t;
static savecand_t g_sc[64]; static int g_nsc;
static void scan_saves_dir(const char *dir, int depth, int *budget, const char *own) {
    if (g_nsc >= 64 || --*budget <= 0) return;
    char rp[1024]; if (!realpath(dir, rp)) return;
    size_t ol = strlen(own); if (!strncmp(rp, own, ol) && (rp[ol] == 0 || rp[ol] == '/')) return;   // la carpeta del juego en uso (partidas, .work…) | the game folder in use
    if (st_looks_like_saves(rp)) {
        struct stat st; savecand_t *c = &g_sc[g_nsc++]; snprintf(c->path, sizeof c->path, "%s", rp); c->chars = st_count_characters(rp); c->mt = stat(rp, &st) ? 0 : st.st_mtime;
        return;
    }
    if (depth <= 0) return;
    DIR *d = opendir(dir); if (!d) return; struct dirent *e;
    while (*budget > 0 && (e = readdir(d))) {
        const char *n = e->d_name; if (!strcmp(n, ".") || !strcmp(n, "..") || (scan_skip(n) && strcmp(n, DM_VORTEX_NAME) && strcmp(n, "D2R Mobile") && strcmp(n, "D2R Vortex"))) continue;
        char p[1024]; if ((size_t)snprintf(p, sizeof p, "%s/%s", dir, n) >= sizeof p) continue;
        struct stat st; if (lstat(p, &st) || !S_ISDIR(st.st_mode)) continue;
        scan_saves_dir(p, depth - 1, budget, own);
    }
    closedir(d);
}
static int cmp_sc(const void *a, const void *b) { const savecand_t *x = a, *y = b; return x->mt < y->mt ? 1 : x->mt > y->mt ? -1 : 0; }   // las más nuevas primero | newest first
static void scan_saves(const char *own) {
    g_nsc = 0; int budget = 60000; const char *h = getenv("HOME");
    if (h) scan_saves_dir(h, 6, &budget, own);
    for (int i = 1; i < g_nd; i++) scan_saves_dir(g_dst[i].path, 6, &budget, own);
    qsort(g_sc, g_nsc, sizeof *g_sc, cmp_sc);
    LOG("launcher: partidas — %d carpetas con partidas encontradas", g_nsc);
}
static void draw_msg(SDL_Renderer *r, const char *title, const char *body, SDL_Color col) {
    frame(r, title, NULL); text_wrap(r, body, 64, 150, LW - 128, 2, col);
    text(r, g_es ? "A / B volver" : "A / B back", 64, LH - 34, 2, C_DIM); SDL_RenderPresent(r);
}
static int wait_ab(int *stick, Uint32 *stick_t) {   // espera A o B; 0 si se cierra la ventana | waits for A or B
    for (;;) { SDL_Event e; if (!SDL_WaitEventTimeout(&e, 200)) continue; int a = ui_action(&e, stick, stick_t); if (a == 9) return 0; if (a == 5 || a == 6) return 1; }
}
static void saves_ui(SDL_Renderer *r, const char *home) {
    char save[1100]; const char *sv = getenv("DM_SAVE"); if (sv && *sv) snprintf(save, sizeof save, "%s", sv); else snprintf(save, sizeof save, "%s/save", home);
    char own[1100]; if (!realpath(home, own)) snprintf(own, sizeof own, "%s", home);   // nada de dentro de la carpeta del juego en uso | nothing inside the game folder in use
    int stick = 0; Uint32 stick_t = 0, cur = 0;
    for (;;) {   // menú | menu
        frame(r, g_es ? "Partidas" : "Saves", g_es ? "Copias compatibles con las de la versión de Android" : "Backups compatible with the Android version");
        static const char *const m_es[2] = { "Exportar partidas", "Importar partidas" }, *const m_en[2] = { "Export saves", "Import saves" };
        static const char *const h_es[2] = { "Copia todas tus partidas, el alijo y los ajustes a una carpeta «D2R Partidas» (en la memoria interna o en la SD).",
                                             "Añade personajes de una copia (hecha aquí o en Android) o de una carpeta con partidas. Los que ya tienes con el mismo nombre no se tocan; un alijo compartido que ya existe se fusiona al abrirlo en el juego." };
        static const char *const h_en[2] = { "Copies all your saves, stash and settings to a \"D2R Partidas\" folder (on internal storage or the SD).",
                                             "Adds characters from a backup (made here or on Android) or from a folder with saves. Characters you already have with the same name are left alone; an existing shared stash is merged when you open it in game." };
        for (unsigned i = 0; i < 2; i++) { int y = 160 + i * 60;
            if (i == cur) { SDL_SetRenderDrawColor(r, 70, 30, 22, 255); SDL_Rect hl = {40, y - 10, LW - 80, 48}; SDL_RenderFillRect(r, &hl); }
            text(r, g_es ? m_es[i] : m_en[i], 64, y, 3, i == cur ? C_WHITE : C_GREY); }
        text_wrap(r, g_es ? h_es[cur] : h_en[cur], 64, 320, LW - 128, 2, C_GREY);
        text(r, g_es ? "Arriba/abajo elegir   A aceptar   B volver" : "Up/down select   A accept   B back", 64, LH - 34, 2, C_DIM);
        SDL_RenderPresent(r);
        { const char *ms = getenv("DM_SAVES_SHOT"); if (ms && *ms) { shot(r, ms); return; } }   // pruebas | tests
        SDL_Event e; if (!SDL_WaitEventTimeout(&e, 200)) continue; int a = ui_action(&e, &stick, &stick_t);
        if (a == 9 || a == 6) return;
        if (a == 1 || a == 2) { cur ^= 1; continue; }
        if (a != 5) continue;
        scan_dests();
        if (cur == 0) {   // exportar: elegir dónde | export: pick where
            int dc = 0;
            for (;;) {
                frame(r, g_es ? "Exportar: dónde guardar la copia" : "Export: where to save the backup", g_es ? "Se crea la carpeta «D2R Partidas»" : "A \"D2R Partidas\" folder is created");
                for (int i = 0; i < g_nd; i++) { int y = LIST_Y + i * LIST_H; char nm[200], fr[32], sz[48];
                    if (i == dc) { SDL_SetRenderDrawColor(r, 70, 30, 22, 255); SDL_Rect hl = {40, y - 6, LW - 80, LIST_H - 4}; SDL_RenderFillRect(r, &hl); }
                    dest_name(g_dst[i].path, nm, sizeof nm); fmt_size(g_dst[i].freeb < 0 ? 0 : g_dst[i].freeb, fr, sizeof fr); snprintf(sz, sizeof sz, g_es ? "%s libres" : "%s free", fr);
                    text(r, nm, 64, y, 2, i == dc ? C_WHITE : C_GREY); text(r, sz, LW - 64 - text_w(sz, 2), y, 2, i == dc ? C_GOLD : C_DIM); }
                text(r, g_es ? "Arriba/abajo elegir   A exportar   B volver" : "Up/down select   A export   B back", 64, LH - 34, 2, C_DIM); SDL_RenderPresent(r);
                SDL_Event e2; if (!SDL_WaitEventTimeout(&e2, 200)) continue; int b = ui_action(&e2, &stick, &stick_t);
                if (b == 9) return; if (b == 6) break;
                if (b == 1 && dc > 0) dc--; else if (b == 2 && dc + 1 < g_nd) dc++;
                else if (b == 5) {
                    char base[1300], stamp[32], where[ST_PATH] = "", err[512] = "", body[ST_PATH + 600]; const char *h = getenv("HOME");
                    if (!strcmp(g_dst[dc].path, "interna")) snprintf(base, sizeof base, "%s/D2R Partidas", h ? h : "."); else snprintf(base, sizeof base, "%s/D2R Partidas", g_dst[dc].path);
                    time_t t = time(NULL); strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", localtime(&t));
                    frame(r, g_es ? "Exportando..." : "Exporting...", NULL); SDL_RenderPresent(r);
                    int k = st_export(save, base, stamp, where, sizeof where, err, sizeof err);
                    LOG("launcher: partidas — exportar → %d %s %s", k, where, err);
                    if (k == ST_EXPORTED) snprintf(body, sizeof body, g_es ? "Copia guardada en:\n%s" : "Backup saved in:\n%s", where);
                    else if (k == ST_EXPORT_EMPTY) snprintf(body, sizeof body, "%s", g_es ? "Todavía no hay partidas que exportar." : "There are no saves to export yet.");
                    else snprintf(body, sizeof body, g_es ? "No se pudo exportar (%s)." : "Export failed (%s).", err);
                    for (char *q = body; *q; q++) if (*q == '\n') *q = ' ';
                    draw_msg(r, g_es ? "Exportar partidas" : "Export saves", body, k == ST_EXPORTED ? C_OK : k == ST_FAILED ? C_RED : C_WHITE);
                    if (!wait_ab(&stick, &stick_t)) return; break;
                }
            }
            continue;
        }
        // importar: elegir carpeta | import: pick a folder
        frame(r, g_es ? "Buscando copias..." : "Looking for backups...", NULL); SDL_RenderPresent(r);
        scan_saves(own);
        int ic = 0, top = 0;
        for (;;) {
            if (top > ic) top = ic; if (ic >= top + LIST_N) top = ic - LIST_N + 1;
            frame(r, g_es ? "Importar: elige la copia" : "Import: pick the backup", g_es ? "Busca en tu carpeta personal y en la SD" : "Looks in your home folder and on the SD");
            if (!g_nsc) text_wrap(r, g_es ? "No encuentro ninguna copia. Pon la carpeta exportada (save-export/<fecha>) o una carpeta con personajes en tu carpeta personal o en la SD."
                                          : "No backup found. Put the exported folder (save-export/<date>) or a folder with characters in your home folder or on the SD.", 64, 180, LW - 128, 2, C_WHITE);
            for (int i = 0; i < LIST_N && top + i < g_nsc; i++) { const savecand_t *c = &g_sc[top + i]; int y = LIST_Y + i * LIST_H, sel = top + i == ic; char nm[200], info[64], tail[1100];
                if (sel) { SDL_SetRenderDrawColor(r, 70, 30, 22, 255); SDL_Rect hl = {40, y - 6, LW - 80, LIST_H - 4}; SDL_RenderFillRect(r, &hl); }
                const char *s1 = strrchr(c->path, '/'); const char *s2 = s1; if (s1) { s2 = s1 - 1; while (s2 > c->path && *s2 != '/') s2--; }
                snprintf(tail, sizeof tail, "%s", s2 && s2 != c->path ? s2 + 1 : c->path); trunc_to(nm, sizeof nm, tail, 56);
                snprintf(info, sizeof info, g_es ? "%d personaje%s" : "%d character%s", c->chars, c->chars == 1 ? "" : "s");
                text(r, nm, 64, y, 2, sel ? C_WHITE : C_GREY); text(r, info, LW - 64 - text_w(info, 2), y, 2, sel ? C_GOLD : C_DIM); }
            if (g_nsc) { char dd[200]; trunc_to(dd, sizeof dd, g_sc[ic].path, 74); text(r, dd, 64, LIST_Y + LIST_N * LIST_H + 10, 2, C_DIM); }
            text(r, g_es ? "Arriba/abajo elegir   A importar   B volver" : "Up/down select   A import   B back", 64, LH - 34, 2, C_DIM); SDL_RenderPresent(r);
            SDL_Event e2; if (!SDL_WaitEventTimeout(&e2, 200)) continue; int b = ui_action(&e2, &stick, &stick_t);
            if (b == 9) return; if (b == 6) break;
            if (b == 1 && ic > 0) ic--; else if (b == 2 && ic + 1 < g_nsc) ic++;
            else if (b == 5 && g_nsc) {
                frame(r, g_es ? "Importando..." : "Importing...", NULL); SDL_RenderPresent(r);
                st_result res; st_import(save, g_sc[ic].path, &res);
                LOG("launcher: partidas — importar %s → %d añadidos [%s] ya estaban [%s] alijo %d %s", g_sc[ic].path, res.kind, res.added, res.skipped, res.merge, res.err);
                char body[6000] = ""; size_t L = 0;
                #define ADD(...) (L += (size_t)snprintf(body + L, sizeof body - L, __VA_ARGS__), L = L >= sizeof body ? sizeof body - 1 : L)
                if (res.kind == ST_IMPORTED) {
                    if (*res.added) ADD(g_es ? "Importado: %s.  " : "Imported: %s.  ", res.added); else ADD("%s", g_es ? "No había nada nuevo que importar.  " : "There was nothing new to import.  ");
                    if (*res.skipped) ADD(g_es ? "Ya los tenías y no se han tocado: %s.  " : "Already here and left alone: %s.  ", res.skipped);
                    if (res.merge == ST_MERGE_QUEUED) ADD("%s", g_es ? "El alijo compartido de la copia se fusionará con el tuyo cuando lo abras en el juego (lo que falte irá a tu inventario)." : "The backup's shared stash will be merged into yours when you open it in game (missing items go to your inventory).");
                    else if (res.merge == ST_MERGE_ALREADY) ADD("%s", g_es ? "El alijo compartido de esta copia ya se había fusionado antes." : "This backup's shared stash was already merged before.");
                    else if (res.merge == ST_MERGE_SAME_INSTALL) ADD("%s", g_es ? "La copia es de esta misma instalación: su alijo compartido no se fusiona (se duplicarían oro y objetos)." : "The backup is from this same install: its shared stash is not merged (gold and items would be doubled).");
                } else if (res.kind == ST_IMPORT_PARTIAL) ADD(g_es ? "Falló a medias (%s) y no se pudo deshacer todo; quedaron: %s." : "It failed halfway (%s) and not everything could be undone; left: %s.", res.err, res.skipped);
                else ADD(g_es ? "No se pudo importar (%s). Tus partidas no han cambiado." : "Import failed (%s). Your saves are unchanged.", res.err);
                #undef ADD
                draw_msg(r, g_es ? "Importar partidas" : "Import saves", body, res.kind == ST_IMPORTED ? C_OK : C_RED);
                if (!wait_ab(&stick, &stick_t)) return; break;
            }
        }
    }
}

// 返回 1 = 开始游戏，0 = 退出 | returns 1 = start the game, 0 = quit

// ---- Multijugador | Multiplayer ----
static void local_ips(char *o, size_t n) {   // IPv4 de las interfaces activas, sin la de bucle | IPv4 of active interfaces, without loopback
    o[0] = 0; struct ifaddrs *ia, *p; if (getifaddrs(&ia)) { snprintf(o, n, "?"); return; }
    for (p = ia; p; p = p->ifa_next) if (p->ifa_addr && p->ifa_addr->sa_family == AF_INET && (p->ifa_flags & IFF_UP) && !(p->ifa_flags & IFF_LOOPBACK)) {
        char a[32]; inet_ntop(AF_INET, &((struct sockaddr_in *)p->ifa_addr)->sin_addr, a, sizeof a); size_t l = strlen(o); snprintf(o + l, n - l, "%s%s", l ? ", " : "", a); }
    freeifaddrs(ia); if (!o[0]) snprintf(o, n, g_es ? "sin red" : "no network");
}
// Una partida anunciada (campos del anuncio «VXIN|…», ver docs/MULTIJUGADOR.md) | one announced game
typedef struct { char ip[32], name[17], plat[16], ver[32], gname[4 * DM_NET_NAME_MAX + 1]; int port, ingame, ely, busy, proto, diff, minlvl, players, max, lock; Uint32 seen; } netgame_t;
// ¿Se puede jugar con ella? mismo protocolo del puente y misma versión de VorteX Inferno | same bridge protocol and same VorteX Inferno version
static int net_compat(const netgame_t *t) { return t->proto == DM_NET_PROTO && !strcmp(t->ver, DM_VORTEX_VERSION); }
static void game_title(const netgame_t *t, char *o, size_t n) {   // nombre de la partida; sin nombre: «Partida de <personaje>» | game name or "<char>'s game"
    if (t->gname[0]) snprintf(o, n, "%s", t->gname);
    else if (t->name[0]) snprintf(o, n, g_es ? "Partida de %s" : "%s's game", t->name);
    else snprintf(o, n, "%s", g_es ? "(sin personaje)" : "(no character)");
}
static const char *diff_name(int d) { static const char *es[] = {"Normal", "Pesadilla", "Infierno"}, *en[] = {"Normal", "Nightmare", "Hell"};
    return d >= 0 && d <= 2 ? (g_es ? es : en)[d] : (g_es ? "eligiendo..." : "choosing..."); }
static int addr_parse(const char *s, int oct[4], int *port) {
    *port = 4000; int n = sscanf(s, "%d.%d.%d.%d:%d", &oct[0], &oct[1], &oct[2], &oct[3], port); if (n < 4) return 0;
    for (int i = 0; i < 4; i++) if (oct[i] < 0 || oct[i] > 255) return 0; return *port > 0 && *port < 65536;
}
// Editor cifra a cifra con la cruceta: «ddd.ddd.ddd.ddd:ddddd» | digit-by-digit editor with the d-pad
static int addr_edit(SDL_Renderer *r) {
    int oct[4], port; if (!addr_parse(g_net_addr, oct, &port)) { oct[0] = 192; oct[1] = 168; oct[2] = 1; oct[3] = 2; port = 4000; }
    char d[24]; snprintf(d, sizeof d, "%03d.%03d.%03d.%03d:%05d", oct[0], oct[1], oct[2], oct[3], port); int cur = 0, stick = 0; Uint32 st = 0;
    const SDL_Color gold = {212, 162, 76, 255}, white = {235, 228, 214, 255}, grey = {150, 140, 128, 255}, red = {220, 90, 70, 255};
    for (;;) {
        int ok = addr_parse(d, oct, &port);
        SDL_SetRenderDrawColor(r, 18, 10, 9, 255); SDL_RenderClear(r);
        text(r, g_es ? "Dirección del anfitrión" : "Host address", 64, 60, 4, gold);
        text_wrap(r, g_es ? "Pide al anfitrión la IP que le enseña su lanzador (o su IP de Tailscale para jugar por internet)."
                          : "Ask the host for the IP its launcher shows (or its Tailscale IP to play over the internet).", 64, 120, LW - 128, 2, grey);
        int x0 = (LW - text_w(d, 6)) / 2, y = 300;
        for (int i = 0; d[i]; i++) { char c[2] = {d[i], 0}; if (i == cur) { SDL_SetRenderDrawColor(r, 90, 40, 24, 255); SDL_Rect h = {x0 + i * 48 - 4, y - 8, 56, 64}; SDL_RenderFillRect(r, &h); }
            text(r, c, x0 + i * 48, y, 6, i == cur ? gold : white); }
        if (!ok) text(r, g_es ? "Dirección no válida (cada número 0-255, puerto 1-65535)" : "Invalid address (each number 0-255, port 1-65535)", 64, 420, 2, red);
        text(r, g_es ? "Izq/der cifra  Arriba/abajo cambiar  A aceptar  B volver" : "Left/right digit  Up/down change  A accept  B back", 64, LH - 34, 2, grey);
        { const char *es = getenv("DM_LAUNCHER_EDITSHOT"); if (es && *es) { shot(r, es); return 0; } }   // pruebas | tests
        SDL_RenderPresent(r);
        SDL_Event e; if (!SDL_WaitEvent(&e)) continue; int a = ui_action(&e, &stick, &st);
        if (a == 9 || a == 6) return 0;
        if (a == 3 || a == 4) { do cur = (cur + (a == 4 ? 1 : -1) + (int)strlen(d)) % (int)strlen(d); while (d[cur] == '.' || d[cur] == ':'); }
        if (a == 1 || a == 2) d[cur] = (char)('0' + (d[cur] - '0' + (a == 1 ? 1 : 9)) % 10);
        if ((a == 5 || a == 7) && ok) { snprintf(g_net_addr, sizeof g_net_addr, "%d.%d.%d.%d:%d", oct[0], oct[1], oct[2], oct[3], port); return 1; }
    }
}

// ---- Búsqueda de partidas en la red local (en segundo plano mientras se ve «Unirse») | LAN discovery while "Join" is shown ----
// Pregunta «VXIN?» cada segundo (difusión a 255.255.255.255, a la de cada interfaz y a 127.0.0.1): los anfitriones contestan con su anuncio
// directamente a esta IP y puerto, que no se pierde como la difusión; además se oyen los anuncios de cada segundo. Caducidad: 10 s (igual en Android).
// "VXIN?" query every second; hosts answer unicast with their announce; announces are heard too. A game expires after 10 s (same on Android).
static int g_ds = -1, g_ng; static netgame_t g_g[16]; static Uint32 g_dq;
static void disc_close(void) { if (g_ds >= 0) close(g_ds); g_ds = -1; g_ng = 0; }
static void disc_open(void) {
    if (g_ds >= 0) return; int s = socket(AF_INET, SOCK_DGRAM, 0), one = 1; if (s < 0) return;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one); setsockopt(s, SOL_SOCKET, SO_BROADCAST, &one, sizeof one);
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(4001), .sin_addr.s_addr = htonl(INADDR_ANY)};
    if (bind(s, (struct sockaddr *)&a, sizeof a)) { LOG("launcher: no puedo escuchar anuncios en el puerto 4001 (errno %d)", errno); close(s); return; }
    fcntl(s, F_SETFL, O_NONBLOCK); g_ds = s; g_dq = 0; g_ng = 0;
}
static int disc_poll(void) {   // 1 si la lista cambió | 1 if the list changed
    if (g_ds < 0) return 0; int s = g_ds, changed = 0;
    if (!g_dq || SDL_GetTicks() - g_dq >= 1000) { g_dq = SDL_GetTicks();
        struct sockaddr_in d = {.sin_family = AF_INET, .sin_port = htons(4001), .sin_addr.s_addr = htonl(INADDR_BROADCAST)};
        sendto(s, "VXIN?", 5, 0, (struct sockaddr *)&d, sizeof d); d.sin_addr.s_addr = htonl(INADDR_LOOPBACK); sendto(s, "VXIN?", 5, 0, (struct sockaddr *)&d, sizeof d);
        struct ifaddrs *ifs = NULL;
        if (!getifaddrs(&ifs)) { for (struct ifaddrs *i = ifs; i; i = i->ifa_next) {
                if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || !(i->ifa_flags & IFF_UP) || (i->ifa_flags & IFF_LOOPBACK) || !(i->ifa_flags & IFF_BROADCAST) || !i->ifa_broadaddr) continue;
                d.sin_addr = ((struct sockaddr_in *)i->ifa_broadaddr)->sin_addr; sendto(s, "VXIN?", 5, 0, (struct sockaddr *)&d, sizeof d); }
            freeifaddrs(ifs); } }
    char m[400]; struct sockaddr_in from; socklen_t fl = sizeof from; ssize_t k;
    while ((k = recvfrom(s, m, sizeof m - 1, 0, (struct sockaddr *)&from, &fl)) > 0) {
        m[k] = 0; netgame_t t = {0}; char *f[16]; int nf = 0; for (char *q = m; q && nf < 16; ) { f[nf++] = q; q = strchr(q, '|'); if (q) *q++ = 0; }   // campos vacíos cuentan (personaje sin nombre)
        if (nf < 6 || strcmp(f[0], "VXIN")) continue;
        t.proto = atoi(f[1]); t.port = atoi(f[2]); t.ingame = atoi(f[3]); t.ely = atoi(f[4]); t.busy = atoi(f[5]); if (nf > 6) snprintf(t.name, sizeof t.name, "%s", f[6]); if (nf > 7) snprintf(t.plat, sizeof t.plat, "%s", f[7]); if (nf > 8) snprintf(t.ver, sizeof t.ver, "%s", f[8]);
        t.diff = -1; t.max = 2; t.players = t.ingame;   // anuncio sin esos campos (protocolo < 4): entonces el máximo era 2
        if (nf > 9) dm_net_clean_name(t.gname, sizeof t.gname, f[9], DM_NET_NAME_MAX); if (nf > 10) t.diff = atoi(f[10]); if (nf > 11) t.minlvl = atoi(f[11]);
        if (nf > 12) t.players = atoi(f[12]); if (nf > 13) t.max = atoi(f[13]); if (nf > 14) t.lock = atoi(f[14]) != 0;
        inet_ntop(AF_INET, &from.sin_addr, t.ip, sizeof t.ip); t.seen = SDL_GetTicks(); int lo = !strncmp(t.ip, "127.", 4), j;
        for (j = 0; j < g_ng; j++) if (g_g[j].port == t.port && !strcmp(g_g[j].name, t.name) && (!strcmp(g_g[j].ip, t.ip) || lo || !strncmp(g_g[j].ip, "127.", 4))) break;   // la misma partida por bucle y por la red: una sola fila, con la IP de red
        if (j < g_ng) { if (lo && strncmp(g_g[j].ip, "127.", 4)) snprintf(t.ip, sizeof t.ip, "%s", g_g[j].ip);
            if (memcmp(&g_g[j], &t, offsetof(netgame_t, seen))) changed = 1; g_g[j] = t; }
        else if (g_ng < 16) { g_g[g_ng++] = t; changed = 1; } }
    for (int j = 0; j < g_ng; j++) if (SDL_GetTicks() - g_g[j].seen > 10000) { g_g[j] = g_g[--g_ng]; j--; changed = 1; }
    return changed;
}
// Sin mayúsculas ni tildes (Latin-1 → ASCII) para buscar | case- and accent-insensitive copy for searching
static void fold(const char *s, char *o, size_t n) {
    static const char map[] = "AAAAAAACEEEEIIIIDNOOOOOxOUUUUYTsaaaaaaaceeeeiiiidnooooo/ouuuuyty";   // U+00C0..U+00FF
    size_t k = 0; while (*s && k + 1 < n) { int c = utf8_next(&s); if (c >= 0xC0) c = map[c - 0xC0]; if (c >= 'A' && c <= 'Z') c += 32; o[k++] = (char)(c < 0x80 ? c : '?'); } o[k] = 0;
}
static int game_passes(const netgame_t *t) {   // filtros de «Unirse»: dificultad (las que aún eligen pasan) y búsqueda por nombre de partida o personaje
    if (g_mp_diff && t->diff >= 0 && t->diff != g_mp_diff - 1) return 0;
    if (!g_mp_search[0]) return 1;
    char w[200], a[200], b[64], ti[200]; fold(g_mp_search, w, sizeof w); game_title(t, ti, sizeof ti); fold(ti, a, sizeof a); fold(t->name, b, sizeof b);
    return strstr(a, w) || strstr(b, w);
}

// ---- Teclado en pantalla (mando, táctil y teclado físico) | on-screen keyboard (controller, touch and physical keyboard) ----
// Devuelve 1 si se acepta (buf cambia), 0 si se cancela. tick(): se llama en cada vuelta (p. ej. seguir buscando partidas);
// preview(): dibuja debajo del teclado (p. ej. cuántas partidas encajan con lo escrito). | returns 1 on accept, 0 on cancel
static const char *const k_osk[4] = { "1234567890-_", "qwertyuiopñ?", "asdfghjkl.,!", "zxcvbnmáéíóú" };
enum { OSK_X = 88, OSK_Y = 236, OSK_W = 88, OSK_H = 60 };
static int osk_key_at(int row, int col, char *o) {   // la tecla (UTF-8) de la fila 0-3; fila 4 = especiales | key of rows 0-3
    const char *p = k_osk[row]; for (int i = 0; i < col && *p; i++) utf8_next(&p); if (!*p) return 0;
    const char *q = p; utf8_next(&q); memcpy(o, p, (size_t)(q - p)); o[q - p] = 0; return 1;
}
static void utf8_put(char *buf, size_t bufsz, int maxch, int c) {   // añade un carácter Latin-1 (sin «|» ni controles) | appends a Latin-1 char
    if (c < 0x20 || c == 0x7f || c == '|' || c > 0xff) return;
    int n = 0; for (const char *p = buf; *p; ) { utf8_next(&p); n++; } if (n >= maxch) return;
    size_t L = strlen(buf); if (c < 0x80) { if (L + 2 > bufsz) return; buf[L] = (char)c; buf[L + 1] = 0; }
    else { if (L + 3 > bufsz) return; buf[L] = (char)(0xC0 | c >> 6); buf[L + 1] = (char)(0x80 | (c & 0x3F)); buf[L + 2] = 0; }
}
static void utf8_pop(char *buf) { size_t L = strlen(buf); while (L && ((unsigned char)buf[L - 1] & 0xC0) == 0x80) L--; if (L) L--; buf[L] = 0; }
static int osk_upper(int c) { return (c >= 'a' && c <= 'z') || (c >= 0xE0 && c <= 0xFE && c != 0xF7) ? c - 32 : c; }
static int text_edit(SDL_Renderer *r, SDL_Window *w, const char *title, const char *hint, char *buf, size_t bufsz, int maxch,
                     int (*tick)(void), void (*preview)(SDL_Renderer *, const char *, int)) {
    char cur[200]; snprintf(cur, sizeof cur, "%s", buf); int row = 1, col = 0, shift = 0, stick = 0; Uint32 st = 0;
    static const int spx[4] = {0, 3, 7, 10}, spw[4] = {3, 4, 3, 2};   // fila 4: Mayús (3) Espacio (4) Borrar (3) Aceptar (2) | row 4 widths
    SDL_StartTextInput(); int done = -1;
    while (done < 0) {
        if (tick) tick();
        SDL_SetRenderDrawColor(r, 18, 10, 9, 255); SDL_RenderClear(r);
        SDL_SetRenderDrawColor(r, 60, 14, 12, 255); SDL_Rect band = {0, 0, LW, 96}; SDL_RenderFillRect(r, &band);
        text(r, title, 60, 30, 4, C_GOLD); text_wrap(r, hint, 64, 108, LW - 128, 2, C_GREY);
        SDL_SetRenderDrawColor(r, 40, 22, 18, 255); SDL_Rect fb = {64, 150, LW - 128, 60}; SDL_RenderFillRect(r, &fb);
        { char shown[220]; snprintf(shown, sizeof shown, "%s_", cur); int n = 0; for (const char *p = shown; *p; ) { utf8_next(&p); n++; }
          const char *sp = shown; while (n > 28) { utf8_next(&sp); n--; } text(r, sp, 80, 162, 4, C_WHITE); }
        for (int rr = 0; rr < 5; rr++) for (int cc = 0; cc < (rr < 4 ? 12 : 4); cc++) {
            int x = rr < 4 ? OSK_X + cc * OSK_W : OSK_X + spx[cc] * OSK_W, y = OSK_Y + rr * (OSK_H + 8), kw = rr < 4 ? OSK_W - 8 : spw[cc] * OSK_W - 8, sel = rr == row && cc == col;
            SDL_SetRenderDrawColor(r, sel ? 150 : 60, sel ? 40 : 30, sel ? 24 : 24, 255); SDL_Rect k = {x, y, kw, OSK_H}; SDL_RenderFillRect(r, &k);
            char lab[16];
            if (rr < 4) { char u[8]; osk_key_at(rr, cc, u); const char *q = u; int c = utf8_next(&q); if (shift) c = osk_upper(c); lab[0] = 0; utf8_put(lab, sizeof lab, 1, c); }
            else snprintf(lab, sizeof lab, "%s", cc == 0 ? (shift ? (g_es ? "MAYÚS" : "SHIFT") : (g_es ? "Mayús" : "Shift")) : cc == 1 ? (g_es ? "Espacio" : "Space") : cc == 2 ? (g_es ? "Borrar" : "Delete") : "OK");
            int sc = rr < 4 ? 4 : 3; text(r, lab, x + (kw - text_w(lab, sc)) / 2, y + (OSK_H - 8 * sc) / 2, sc, sel ? C_WHITE : C_GREY); }
        if (preview) preview(r, cur, OSK_Y + 5 * (OSK_H + 8) + 8);
        text(r, g_es ? "A tecla  B borrar  X mayús  Y espacio  Start aceptar  Select cancelar" : "A key  B delete  X shift  Y space  Start accept  Select cancel", 64, LH - 34, 2, C_DIM);
        { const char *os = getenv("DM_LAUNCHER_OSKSHOT"); if (os && *os) { shot(r, os); done = 0; break; } }   // pruebas | tests
        SDL_RenderPresent(r);
        SDL_Event e; if (!SDL_WaitEventTimeout(&e, tick ? 250 : 1000)) continue;
        int press = 0;   // 1 pulsar la tecla elegida | press the selected key
        switch (e.type) {
        case SDL_QUIT: done = 0; break;
        case SDL_TEXTINPUT: { const char *p = e.text.text; while (*p) { int c = utf8_next(&p); utf8_put(cur, sizeof cur, maxch, c); } break; }
        case SDL_KEYDOWN:
            switch (e.key.keysym.sym) { case SDLK_RETURN: case SDLK_KP_ENTER: done = 1; break; case SDLK_ESCAPE: done = 0; break; case SDLK_BACKSPACE: utf8_pop(cur); break;
            case SDLK_UP: row = (row + 4) % 5; break; case SDLK_DOWN: row = (row + 1) % 5; break; case SDLK_LEFT: col--; break; case SDLK_RIGHT: col++; break; } break;
        case SDL_CONTROLLERBUTTONDOWN:
            switch (e.cbutton.button) { case SDL_CONTROLLER_BUTTON_A: press = 1; break; case SDL_CONTROLLER_BUTTON_B: utf8_pop(cur); break;
            case SDL_CONTROLLER_BUTTON_X: shift = !shift; break; case SDL_CONTROLLER_BUTTON_Y: utf8_put(cur, sizeof cur, maxch, ' '); break;
            case SDL_CONTROLLER_BUTTON_START: done = 1; break; case SDL_CONTROLLER_BUTTON_BACK: done = 0; break;
            case SDL_CONTROLLER_BUTTON_DPAD_UP: row = (row + 4) % 5; break; case SDL_CONTROLLER_BUTTON_DPAD_DOWN: row = (row + 1) % 5; break;
            case SDL_CONTROLLER_BUTTON_DPAD_LEFT: col--; break; case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: col++; break; } break;
        case SDL_CONTROLLERAXISMOTION: { int a = ui_action(&e, &stick, &st); if (a == 1) row = (row + 4) % 5; else if (a == 2) row = (row + 1) % 5; else if (a == 3) col--; else if (a == 4) col++; break; }
        case SDL_MOUSEBUTTONDOWN: case SDL_FINGERDOWN: {
            int x, y; if (e.type == SDL_FINGERDOWN) { int ww, wh; SDL_GetWindowSize(w, &ww, &wh); float lx, ly; SDL_RenderWindowToLogical(r, (int)(e.tfinger.x * ww), (int)(e.tfinger.y * wh), &lx, &ly); x = (int)lx; y = (int)ly; }
            else { if (e.button.which == SDL_TOUCH_MOUSEID) break; x = e.button.x; y = e.button.y; }
            int rr = (y - OSK_Y) / (OSK_H + 8); if (y < OSK_Y || rr > 4) break;
            if (rr < 4) { int cc = (x - OSK_X) / OSK_W; if (x < OSK_X || cc > 11) break; row = rr; col = cc; press = 1; }
            else for (int cc = 0; cc < 4; cc++) if (x >= OSK_X + spx[cc] * OSK_W && x < OSK_X + (spx[cc] + spw[cc]) * OSK_W) { row = 4; col = cc; press = 1; }
            break; }
        }
        int nc = row < 4 ? 12 : 4; col = (col % nc + nc) % nc;
        if (press) {
            if (row < 4) { char u[8]; osk_key_at(row, col, u); const char *q = u; int c = utf8_next(&q); utf8_put(cur, sizeof cur, maxch, shift ? osk_upper(c) : c); }
            else if (col == 0) shift = !shift; else if (col == 1) utf8_put(cur, sizeof cur, maxch, ' '); else if (col == 2) utf8_pop(cur); else done = 1;
        }
    }
    SDL_StopTextInput();
    if (done == 1) { dm_net_clean_name(buf, bufsz, cur, maxch); return 1; }
    return 0;
}

// ---- Comprobar la contraseña antes de arrancar el juego | check the password before starting the game ----
// Conexión corta al puente del anfitrión con el mismo saludo que el juego: 'H' → 'W' (reto) → 'K' (HMAC) → 'k' o 'X'. Así una contraseña mal
// puesta se dice aquí y no después de cargar la partida. El anfitrión la cuenta como un intento (3 fallos seguidos → espera).
// Short connection to the host's bridge with the game's own greeting; a wrong password is reported here instead of after loading.
// Devuelve | returns: 0 vale (o no hace falta), 1 la partida pide contraseña y no se dio, -1 no responde, -2 rechazo (motivo en why)
static int nc_frame(int fd, uint8_t *b, uint32_t cap, uint32_t *n) {   // lee un marco (u32 longitud + datos), 3 s como mucho
    uint8_t h[4]; for (uint32_t k = 0; k < 4; ) { ssize_t g = recv(fd, h + k, 4 - k, 0); if (g <= 0) return -1; k += (uint32_t)g; }
    uint32_t L = h[0] | h[1] << 8 | h[2] << 16 | (uint32_t)h[3] << 24; if (!L || L > 0x10000) return -1;
    for (uint32_t k = 0; k < L; ) { uint8_t junk[256]; uint8_t *dst = k < cap ? b + k : junk; uint32_t want = k < cap ? (L - k < cap - k ? L - k : cap - k) : (L - k < sizeof junk ? L - k : (uint32_t)sizeof junk);
        ssize_t g = recv(fd, dst, want, 0); if (g <= 0) return -1; k += (uint32_t)g; }
    *n = L < cap ? L : cap; return 0;
}
static void nc_send(int fd, const uint8_t *p, uint32_t n) { uint8_t m[128] = {n & 0xff, n >> 8 & 0xff, 0, 0}; if (n > sizeof m - 4) return; memcpy(m + 4, p, n); send(fd, m, n + 4, MSG_NOSIGNAL); }
static int net_talk(int fd, const char *pass, char *why, size_t wn);
static int net_check(const char *ip, int port, const char *pass, char *why, size_t wn) {
#ifdef VX_ONLINE   // ip puede ser también un código de partida, una IPv6 o un nombre (port < 0: va dentro) | ip may be a code, IPv6 or name
    char t[200]; if (port > 0) snprintf(t, sizeof t, strchr(ip, ':') ? "[%s]:%d" : "%s:%d", ip, port); else snprintf(t, sizeof t, "%s", ip);
    struct sockaddr_storage as[4]; socklen_t al[4]; int na = vxo_resolve(t, as, al, 4), fd = -1;
    for (int i = 0; i < na && fd < 0; i++) fd = vxo_connect_to(&as[i], al[i], 3000);
    if (fd < 0) return na ? -1 : -3;
#else
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port)}; if (inet_pton(AF_INET, ip, &a.sin_addr) != 1) return -1;
    int fd = socket(AF_INET, SOCK_STREAM, 0); if (fd < 0) return -1;
    fcntl(fd, F_SETFL, O_NONBLOCK);
    if (connect(fd, (struct sockaddr *)&a, sizeof a) && errno != EINPROGRESS) { close(fd); return -1; }
    struct pollfd pf = {fd, POLLOUT, 0}; int err = 0; socklen_t el = sizeof err;
    if (poll(&pf, 1, 3000) != 1 || getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &el) || err) { close(fd); return -1; }
    fcntl(fd, F_SETFL, 0);
#endif
    return net_talk(fd, pass, why, wn);
}
static int net_talk(int fd, const char *pass, char *why, size_t wn) {
    int one = 1, res = -1; setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    struct timeval tv = {3, 0}; setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    uint8_t h[2 + 1 + 40 + 32 + 16] = {0xff, 'H', DM_NET_PROTO}; strncpy((char *)h + 3, GAME_BUILD_ID_main, 39); strncpy((char *)h + 43, DM_VORTEX_VERSION, 31); strncpy((char *)h + 75, "linux", 15);
    nc_send(fd, h, sizeof h);
    uint8_t b[256]; uint32_t n; int sent_k = 0;
    for (int guard = 0; guard < 32; guard++) {
        if (nc_frame(fd, b, sizeof b, &n)) break;
        if (n < 2 || b[0] != 0xff) continue;   // ping u otros | pings or others
        if (b[1] == 'X') { char raw[200]; uint32_t k = n - 2 < sizeof raw - 1 ? n - 2 : (uint32_t)sizeof raw - 1; memcpy(raw, b + 2, k); raw[k] = 0; dm_nx_text(why, wn, raw, g_es); res = -2; break; }
        if (b[1] == 'k') { res = 0; break; }
        if (b[1] == 'W' && n >= 2 + 3 + 16 + 4 + DM_NET_NONCE + 2 && !sent_k) {
            if (!b[41]) { res = 0; break; }   // sin contraseña | no password
            if (!pass) { res = 1; break; }
            uint8_t k[2 + 32] = {0xff, 'K'}; dm_net_pass_answer(pass, b + 25, k + 2); nc_send(fd, k, sizeof k); sent_k = 1; continue; }
        if (b[1] == 'W') { res = 0; break; }   // anfitrión de otro protocolo: que lo diga el juego | other protocol: the game will say
    }
    shutdown(fd, SHUT_RDWR); close(fd); return res;
}
static void draw_busy(SDL_Renderer *r, const char *title, const char *body) { frame(r, title, ""); text_wrap(r, body, 64, 160, LW - 128, 3, C_WHITE); SDL_RenderPresent(r); }
// Unirse a ip:puerto (pide la contraseña si hace falta y la comprueba). 1 = DM_NET_JOIN (y DM_NET_PASS) puestos | join (asks/checks the password)
static int join_game(SDL_Renderer *r, SDL_Window *w, const char *ip, int port, int lock, const char *label) {
    char pass[4 * DM_NET_PASS_MAX + 1] = "", why[300], t[200]; int stick = 0; Uint32 st = 0; const char *auto_pw = getenv("DM_LAUNCHER_AUTOJOIN");
    for (int tries = 0; tries < 4; tries++) {
        if (lock) {
            snprintf(t, sizeof t, g_es ? "Contraseña de «%s»" : "Password for \"%s\"", label);
            if (auto_pw && *auto_pw) { const char *e = getenv("DM_NET_PASS"); snprintf(pass, sizeof pass, "%s", e ? e : ""); }   // pruebas | tests
            else if (!text_edit(r, w, t, g_es ? "Esta partida tiene contraseña. Pídesela al anfitrión." : "This game has a password. Ask the host for it.", pass, sizeof pass, DM_NET_PASS_MAX, NULL, NULL)) return 0;
        }
        draw_busy(r, g_es ? "Conectando..." : "Connecting...", g_es ? "Comprobando la partida con el anfitrión." : "Checking the game with the host.");
        int c = net_check(ip, port, lock ? pass : NULL, why, sizeof why);
        LOG("launcher: comprobación de %s:%d → %d%s%s", ip, port, c, c == -2 ? " " : "", c == -2 ? why : "");
        if (c == -3) { draw_msg(r, g_es ? "Código no válido" : "Invalid code", g_es ? "Revisa el código de partida (o la dirección): no se entiende o le falta alguna letra." : "Check the game code (or address): it can't be read or a character is missing.", C_RED);
            wait_ab(&stick, &st); return 0; }
        if (c == 1) { lock = 1; continue; }   // pide contraseña (dirección manual) | needs a password (manual address)
        if (c == -2) {
            if (auto_pw && *auto_pw) return 0;
            char body[400]; snprintf(body, sizeof body, "%c%s.", why[0] >= 'a' && why[0] <= 'z' ? why[0] - 32 : why[0], why + 1);
            draw_msg(r, g_es ? "No se puede entrar" : "Can't join", body, C_RED); if (!wait_ab(&stick, &st)) return 0; return 0; }
        if (c == -1 && !(auto_pw && *auto_pw)) {
            draw_msg(r, g_es ? "El anfitrión no responde" : "The host does not answer",
                     g_es ? "Puede que su juego aún esté cargando. A: unirse igualmente (el juego lo reintenta durante 10 minutos). B: volver."
                          : "Its game may still be loading. A: join anyway (the game keeps retrying for 10 minutes). B: back.", C_GOLD);
            SDL_Event e; int a = 0; while (!a) { if (!SDL_WaitEvent(&e)) continue; a = ui_action(&e, &stick, &st); if (a != 5 && a != 6 && a != 9 && a != 7) a = 0; }
            if (a != 5 && a != 7) return 0; }
        char j[200]; if (port > 0) snprintf(j, sizeof j, strchr(ip, ':') ? "[%s]:%d" : "%s:%d", ip, port); else snprintf(j, sizeof j, "%s", ip); setenv("DM_NET_JOIN", j, 1);
        if (lock) setenv("DM_NET_PASS", pass, 1); else unsetenv("DM_NET_PASS");
        LOG("launcher: me uno a %s («%s»%s)", j, label, lock ? ", con contraseña" : ""); return 1;
    }
    return 0;
}

// ---- Pantalla principal: filas de la pestaña activa | main screen: rows of the active tab ----
enum { RK_OPT, RK_MODE, RK_NAME, RK_MINLVL, RK_MAX, RK_PASS, RK_KEEP, RK_DIFF, RK_SEARCH, RK_GAME, RK_MANUAL, RK_EMPTY, RK_PUBLIC, RK_CODE, RK_PLAY, RK_QUIT };   // RK_PUBLIC / RK_CODE: VX_ONLINE
typedef struct { int kind, idx, y; } rowref_t;   // y < 0: fuera de la vista (lista desplazada) | off-screen (scrolled list)
static int g_gtop;   // primera partida visible | first visible game
static int build_rows(rowref_t *o, int want_game) {   // want_game: índice en la lista filtrada que debe verse (-1 = da igual)
    int n = 0, slot = 0;
    #define ROW(k, i) do { o[n].kind = (k); o[n].idx = (i); o[n].y = ROW_Y + slot++ * ROW_H; n++; } while (0)
    if (g_tab == 0) for (int i = 0; i < NOPT; i++) ROW(RK_OPT, i);
    else { ROW(RK_MODE, 0);
        if (g_mp_mode == 1) { ROW(RK_NAME, 0); ROW(RK_MINLVL, 0); ROW(RK_MAX, 0); ROW(RK_PASS, 0); ROW(RK_KEEP, 0);
#ifdef VX_ONLINE
            ROW(RK_PUBLIC, 0);
#endif
        }
        else if (g_mp_mode == 2) { ROW(RK_DIFF, 0); ROW(RK_SEARCH, 0);
            int vis[16], nv = 0; for (int j = 0; j < g_ng; j++) if (game_passes(&g_g[j])) vis[nv++] = j;
            if (!nv) ROW(RK_EMPTY, 0);
            else { if (want_game >= 0) { if (want_game < g_gtop) g_gtop = want_game; if (want_game >= g_gtop + GAME_SLOTS) g_gtop = want_game - GAME_SLOTS + 1; }
                if (g_gtop > nv - GAME_SLOTS) g_gtop = nv - GAME_SLOTS; if (g_gtop < 0) g_gtop = 0;
                for (int j = 0; j < nv; j++) { o[n].kind = RK_GAME; o[n].idx = vis[j]; o[n].y = j >= g_gtop && j < g_gtop + GAME_SLOTS ? ROW_Y + (slot + j - g_gtop) * ROW_H : -1; n++; }
                slot += nv < GAME_SLOTS ? nv : GAME_SLOTS; }
            ROW(RK_MANUAL, 0);
#ifdef VX_ONLINE
            ROW(RK_CODE, 0);
#endif
        } }
    #undef ROW
    o[n].kind = RK_PLAY; o[n].idx = 0; o[n].y = PLAY_Y; n++; o[n].kind = RK_QUIT; o[n].idx = 0; o[n].y = PLAY_Y; n++;
    return n;
}
static void shoulder_names(SDL_GameController *c, const char **l, const char **rr) {   // nombres de L1/R1 según la opción de iconos | by the icon option
    const char *v = k_opt[opt_index("glyph")].val[g_sel[opt_index("glyph")]]; int t = 0;
    if (!*v && c) {
#if SDL_VERSION_ATLEAST(2, 0, 12)
        switch ((int)SDL_GameControllerGetType(c)) { case SDL_CONTROLLER_TYPE_PS3: case SDL_CONTROLLER_TYPE_PS4:
#if SDL_VERSION_ATLEAST(2, 0, 14)
        case SDL_CONTROLLER_TYPE_PS5:
#endif
            t = 1; break; case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO: t = 2; break; default: break; }
#endif
    } else t = !strcmp(v, "ps") ? 1 : !strcmp(v, "switch") ? 2 : 0;
    *l = t == 1 ? "L1" : t == 2 ? "L" : "LB"; *rr = t == 1 ? "R1" : t == 2 ? "R" : "RB";
}
static void draw_lock(SDL_Renderer *r, int x, int y, SDL_Color c) {   // candado 14×18 (la fuente no lo trae) | padlock icon
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, 255); SDL_Rect s[4] = {{x, y + 8, 14, 10}, {x + 2, y + 1, 3, 8}, {x + 9, y + 1, 3, 8}, {x + 2, y, 10, 3}};
    SDL_RenderFillRects(r, s, 4);
}
static char g_flash[240]; static Uint32 g_flash_t;   // aviso corto en la zona de ayuda | short notice in the hint area
static void draw_main(SDL_Renderer *r, const rowref_t *rows, int nr, int cur, SDL_GameController *pad) {
    const SDL_Color gold = C_GOLD, white = C_WHITE, grey = C_GREY, dim = C_DIM;
    SDL_SetRenderDrawColor(r, 18, 10, 9, 255); SDL_RenderClear(r);
    SDL_SetRenderDrawColor(r, 60, 14, 12, 255); SDL_Rect band = {0, 0, LW, 112}; SDL_RenderFillRect(r, &band);
    text(r, "VORTEX INFERNO", 56, 32, 4, gold);   // escala 4: con 5 pisaba los atajos de la derecha | scale 4: 5 overlapped the hotkeys
    { const char *hk = *g_where ? (g_es ? "X: YouTube   Y: partidas   Select: ubicación" : "X: YouTube   Y: saves   Select: location") : (g_es ? "X: YouTube   Y: partidas" : "X: YouTube   Y: saves");
      text(r, hk, LW - 64 - text_w(hk, 2), 40, 2, grey); }
    { const SDL_Color yt = {230, 70, 60, 255}; char v[64]; snprintf(v, sizeof v, "v%s  -  ", DM_VORTEX_VERSION);
      text(r, v, 64, 80, 2, grey); text(r, "YouTube: RedVorteX-TV", 64 + text_w(v, 2), 80, 2, yt); }
    if (*g_where) text(r, g_where, LW - 64 - text_w(g_where, 2), 80, 2, grey);
    // pestañas | tabs
    for (int t = 0; t < 2; t++) { const SDL_Rect *k = &k_tab[t]; const char *lab = t ? (g_es ? "MULTIJUGADOR" : "MULTIPLAYER") : (g_es ? "JUEGO" : "GAME");
        SDL_SetRenderDrawColor(r, t == g_tab ? 90 : 34, t == g_tab ? 36 : 20, t == g_tab ? 24 : 16, 255); SDL_RenderFillRect(r, k);
        if (t == g_tab) { SDL_SetRenderDrawColor(r, gold.r, gold.g, gold.b, 255); SDL_Rect u = {k->x, k->y + k->h - 3, k->w, 3}; SDL_RenderFillRect(r, &u); }
        text(r, lab, k->x + (k->w - text_w(lab, 3)) / 2, k->y + 8, 3, t == g_tab ? white : grey);
        if (t == 1 && g_mp_mode) { SDL_SetRenderDrawColor(r, gold.r, gold.g, gold.b, 255); SDL_Rect d = {k->x + 4, k->y + 4, 6, 6}; SDL_RenderFillRect(r, &d); } }   // multijugador activo
    { const char *sl, *sr; shoulder_names(pad, &sl, &sr); char h[120]; snprintf(h, sizeof h, g_es ? "%s / %s o toca la pestaña para cambiar (Tab)" : "%s / %s or tap a tab to switch (Tab)", sl, sr);
      text(r, h, LW - 40 - text_w(h, 2), TAB_Y + 13, 2, grey); }
    const rowref_t *cr = &rows[cur];
    for (int i = 0; i < nr; i++) {
        const rowref_t *w = &rows[i]; if (w->kind >= RK_PLAY || w->y < 0) continue; int y = w->y, sel = i == cur;
        if (sel) { SDL_SetRenderDrawColor(r, 70, 30, 22, 255); SDL_Rect hl = {40, y - 8, LW - 80, ROW_H - 6}; SDL_RenderFillRect(r, &hl); }
        char lb[120] = "", vb[220] = ""; int arrows = 1; SDL_Color vc = sel ? gold : white;
        switch (w->kind) {
        case RK_OPT: snprintf(lb, sizeof lb, "%s", g_es ? k_opt[w->idx].es : k_opt[w->idx].en); snprintf(vb, sizeof vb, "%s", g_es ? k_opt[w->idx].ves[g_sel[w->idx]] : k_opt[w->idx].ven[g_sel[w->idx]]); break;
        case RK_MODE: { static const char *es[] = {"Jugar solo", "Crear partida", "Unirse a una partida"}, *en[] = {"Play alone", "Host a game", "Join a game"};
            snprintf(lb, sizeof lb, "%s", g_es ? "Modo" : "Mode"); snprintf(vb, sizeof vb, "%s", (g_es ? es : en)[g_mp_mode]); break; }
        case RK_NAME: snprintf(lb, sizeof lb, "%s", g_es ? "Nombre de la partida" : "Game name"); arrows = 0;
            if (*g_mp_name) snprintf(vb, sizeof vb, "%s", g_mp_name); else { snprintf(vb, sizeof vb, "%s", g_es ? "(Partida de tu personaje)" : "(Your character's game)"); vc = dim; } break;
        case RK_MINLVL: snprintf(lb, sizeof lb, "%s", g_es ? "Nivel mínimo del personaje" : "Minimum character level");
            if (g_mp_minlvl) snprintf(vb, sizeof vb, "%d", g_mp_minlvl); else snprintf(vb, sizeof vb, "%s", g_es ? "Sin mínimo" : "No minimum"); break;
        case RK_MAX: snprintf(lb, sizeof lb, "%s", g_es ? "Máximo de jugadores" : "Maximum players"); snprintf(vb, sizeof vb, "%d", g_mp_max); break;
        case RK_PASS: snprintf(lb, sizeof lb, "%s", g_es ? "Contraseña" : "Password"); arrows = 0;
            if (*g_mp_pass) { int k = 0; for (const char *p = g_mp_pass; *p && k < 32; k++) { utf8_next(&p); vb[k] = '*'; } vb[k] = 0; } else { snprintf(vb, sizeof vb, "%s", g_es ? "Sin contraseña" : "No password"); vc = dim; } break;
        case RK_KEEP: snprintf(lb, sizeof lb, "%s", g_es ? "Recordar la contraseña" : "Remember the password"); snprintf(vb, sizeof vb, "%s", g_mp_keep ? (g_es ? "Sí" : "Yes") : "No"); break;
        case RK_DIFF: { static const char *es[] = {"Todas", "Normal", "Pesadilla", "Infierno"}, *en[] = {"All", "Normal", "Nightmare", "Hell"};
            snprintf(lb, sizeof lb, "%s", g_es ? "Dificultad" : "Difficulty"); snprintf(vb, sizeof vb, "%s", (g_es ? es : en)[g_mp_diff]); break; }
        case RK_SEARCH: snprintf(lb, sizeof lb, "%s", g_es ? "Buscar por nombre" : "Search by name"); arrows = 0;
            if (*g_mp_search) snprintf(vb, sizeof vb, "%s", g_mp_search); else { snprintf(vb, sizeof vb, "%s", g_es ? "(todas)" : "(all)"); vc = dim; } break;
        case RK_EMPTY: text(r, g_ng ? (g_es ? "Ninguna partida encaja con el filtro" : "No game matches the filter") : (g_es ? "Buscando partidas en tu red local..." : "Looking for games on your local network..."), 64, y, 3, dim); continue;
        case RK_MANUAL: snprintf(lb, sizeof lb, g_es ? "Dirección manual: %s" : "Manual address: %s", g_net_addr); arrows = 0; break;
#ifdef VX_ONLINE
        case RK_PUBLIC: snprintf(lb, sizeof lb, "%s", g_es ? "Abrir a Internet" : "Open to the Internet"); snprintf(vb, sizeof vb, "%s", g_mp_public ? (g_es ? "Sí" : "Yes") : "No"); break;
        case RK_CODE: snprintf(lb, sizeof lb, "%s", g_es ? "Código de partida (Internet)" : "Game code (Internet)"); arrows = 0;
            if (*g_net_code) snprintf(vb, sizeof vb, "%s", g_net_code); else { snprintf(vb, sizeof vb, "%s", g_es ? "(escribir o pegar)" : "(type or paste)"); vc = dim; } break;
#endif
        case RK_GAME: { const netgame_t *t = &g_g[w->idx]; char ti[200], tt[200]; game_title(t, ti, sizeof ti); trunc_to(tt, sizeof tt, ti, 24);
            int ok = net_compat(t) && t->ingame && !t->busy; SDL_Color c = ok ? (sel ? white : grey) : dim; text(r, tt, 64, y, 3, c);
            char info[160]; if (!net_compat(t)) snprintf(info, sizeof info, g_es ? "otra versión (%s)" : "other version (%s)", t->ver[0] ? t->ver : (g_es ? "antigua" : "old"));
            else if (!t->ingame) snprintf(info, sizeof info, "%s", g_es ? "aún no ha entrado" : "not in game yet");
            else { snprintf(info, sizeof info, "%s  %d/%d", diff_name(t->diff), t->players, t->max); if (t->minlvl) { size_t L = strlen(info); snprintf(info + L, sizeof info - L, g_es ? "  nivel %d+" : "  level %d+", t->minlvl); }
                if (t->busy) { size_t L = strlen(info); snprintf(info + L, sizeof info - L, "%s", g_es ? "  llena" : "  full"); } }
            int iw = text_w(info, 2), x = LW - 64 - iw - (t->lock ? 26 : 0); text(r, info, x, y + 4, 2, ok ? (sel ? gold : white) : dim);
            if (t->lock) draw_lock(r, LW - 64 - 14, y + 2, ok ? gold : dim); continue; }
        }
        text(r, lb, 64, y, 3, sel ? white : grey);
        char vv[260]; snprintf(vv, sizeof vv, arrows ? "< %s >" : "%s", vb); int vw = text_w(vv, 3), vx = LW - 64 - vw; if (vx < 64 + text_w(lb, 3) + 24) { trunc_to(vv, sizeof vv, vb, 18); vx = LW - 64 - text_w(vv, 3); }
        text(r, vv, vx, y, 3, vc);
    }
    { int nvis = 0, first = -1, last = -1; for (int i = 0; i < nr; i++) if (rows[i].kind == RK_GAME) { nvis++; if (rows[i].y >= 0) { if (first < 0) first = i; last = i; } }   // flechas si la lista sigue | scroll marks
      if (nvis > GAME_SLOTS) { if (first >= 0 && rows[first - 1].kind != RK_GAME) {} else if (first >= 0) text(r, "^", LW - 40, rows[first].y, 2, gold);
          if (last >= 0 && rows[last + 1].kind == RK_GAME) text(r, "v", LW - 40, rows[last].y + 8, 2, gold); } }
    int by = PLAY_Y, bw = 300, bh = PLAY_H; const char *lp = g_es ? "JUGAR" : "PLAY", *lq = g_es ? "SALIR" : "QUIT";
    SDL_Rect bp = {LW / 2 - bw - 20, by, bw, bh}, bq = {LW / 2 + 20, by, bw, bh};
    SDL_SetRenderDrawColor(r, cr->kind == RK_PLAY ? 150 : 80, cr->kind == RK_PLAY ? 40 : 24, 24, 255); SDL_RenderFillRect(r, &bp);
    SDL_SetRenderDrawColor(r, cr->kind == RK_QUIT ? 90 : 45, cr->kind == RK_QUIT ? 80 : 40, cr->kind == RK_QUIT ? 72 : 36, 255); SDL_RenderFillRect(r, &bq);
    text(r, lp, bp.x + (bw - text_w(lp, 4)) / 2, by + (bh - 32) / 2, 4, white); text(r, lq, bq.x + (bw - text_w(lq, 4)) / 2, by + (bh - 32) / 2, 4, white);
    // ayuda de la fila elegida | hint for the selected row
    char h[400] = ""; SDL_Color hc = grey;
    if (g_flash[0] && SDL_GetTicks() - g_flash_t < 5000) { snprintf(h, sizeof h, "%s", g_flash); hc = C_RED; }
    else switch (cr->kind) {
    case RK_OPT: snprintf(h, sizeof h, "%s", g_es ? k_opt[cr->idx].hint_es : k_opt[cr->idx].hint_en); break;
    case RK_MODE:
        if (g_mp_mode == 1) { char ips[160]; local_ips(ips, sizeof ips); snprintf(h, sizeof h, g_es ? "Tu partida se anuncia en la red local. Para unirse a mano: %s (puerto 4000)." : "Your game is announced on the local network. To join manually: %s (port 4000).", ips); }
        else if (g_mp_mode == 2) snprintf(h, sizeof h, "%s", g_es ? "Elige una partida de la lista y pulsa A. Las de tu red local salen solas; si no, usa la dirección manual." : "Pick a game from the list and press A. Games on your local network show up by themselves; otherwise use the manual address.");
        else snprintf(h, sizeof h, "%s", g_es ? "Crear partida: otros se unen a la tuya en la red local. Unirse: entras en la de otro." : "Host a game: others join yours on the local network. Join: you enter someone else's.");
        break;
    case RK_NAME: snprintf(h, sizeof h, g_es ? "El nombre que verán los demás en su lista (hasta %d letras). A: escribir. Vacío: «Partida de» y tu personaje." : "The name others see in their list (up to %d letters). A: type. Empty: your character's name.", DM_NET_NAME_MAX); break;
    case RK_MINLVL: snprintf(h, sizeof h, "%s", g_es ? "Si el personaje de quien se une no llega a este nivel, no puede entrar. Lo comprueba tu partida." : "If the joining character is below this level it cannot enter. Your game checks it."); break;
    case RK_MAX: snprintf(h, sizeof h, "%s", g_es ? "Contándote a ti: de 2 a 8 jugadores. Más de 4 puede ir lento si tu equipo no es potente." : "Including you: 2 to 8 players. More than 4 may run slowly if your device is not powerful."); break;
    case RK_PASS: snprintf(h, sizeof h, "%s", g_es ? "Opcional; A: escribirla (vacía = sin contraseña). Quien se una tendrá que ponerla. No viaja por la red: se comprueba con un reto." : "Optional; A: type it (empty = no password). Whoever joins must enter it. It never travels over the network: a challenge checks it."); break;
    case RK_KEEP: snprintf(h, sizeof h, "%s", g_es ? "Sí: se guarda en launcher.cfg en este equipo para la próxima vez." : "Yes: it is saved in launcher.cfg on this device for next time."); break;
    case RK_DIFF: snprintf(h, sizeof h, "%s", g_es ? "Solo las partidas de esa dificultad. Las que aún están eligiendo salen siempre." : "Only games at that difficulty. Games still choosing always show."); break;
    case RK_SEARCH: snprintf(h, sizeof h, "%s", g_es ? "A: escribir. Filtra por el nombre de la partida o del personaje, sin distinguir mayúsculas ni tildes." : "A: type. Filters by game or character name, ignoring case and accents."); break;
    case RK_GAME: { const netgame_t *t = &g_g[cr->idx]; snprintf(h, sizeof h, g_es ? "Personaje: %s (%s, %s)  -  %s:%d  -  versión %s%s" : "Character: %s (%s, %s)  -  %s:%d  -  version %s%s",
            t->name[0] ? t->name : "-", t->ely ? "Elysium" : "normal", t->plat[0] ? t->plat : "?", t->ip, t->port, t->ver[0] ? t->ver : "?", t->lock ? (g_es ? "  -  con contraseña" : "  -  password") : ""); break; }
#ifdef VX_ONLINE
    case RK_PUBLIC:
        if (!g_mp_public) snprintf(h, sizeof h, "%s", g_es ? "Sí: tu equipo abre el puerto en tu router (UPnP / NAT-PMP / PCP) y te da un código para pasárselo a tu amigo por privado. Sin servidores: nadie más ve la partida."
                                                          : "Yes: your device opens the port on your router (UPnP / NAT-PMP / PCP) and gives you a code to send your friend privately. No servers: nobody else sees the game.");
        else if (SDL_AtomicGet(&g_vx_state) != 2) snprintf(h, sizeof h, "%s", g_es ? "Abriendo el puerto en tu router..." : "Opening the port on your router...");
        else if (g_vx_st.ok4 || g_vx_st.ok6) { hc = gold;
            snprintf(h, sizeof h, g_es ? "Código: %s%s%s%s  -  A: copiarlo. Pásaselo a tu amigo por privado; dentro del juego también sale.%s%s"
                                       : "Code: %s%s%s%s  -  A: copy it. Send it to your friend privately; it also shows in game.%s%s",
                     g_vx_st.ok4 ? g_vx_st.code4 : g_vx_st.code6, g_vx_st.ok4 && g_vx_st.ok6 ? (g_es ? "  (IPv6: " : "  (IPv6: ") : "", g_vx_st.ok4 && g_vx_st.ok6 ? g_vx_st.code6 : "",
                     g_vx_st.ok4 && g_vx_st.ok6 ? ")" : "", !g_vx_st.ok4 ? (g_es ? " Solo IPv6: " : " IPv6 only: ") : "", !g_vx_st.ok4 ? (g_es ? g_vx_st.why : g_vx_st.why_en) : ""); }
        else { hc = C_RED; snprintf(h, sizeof h, g_es ? "No se pudo: %s. Alternativa: una VPN entre los dos (Tailscale, ZeroTier) y la dirección manual." : "Could not: %s. Alternative: a VPN between both (Tailscale, ZeroTier) and the manual address.", g_es ? g_vx_st.why : g_vx_st.why_en); }
        break;
    case RK_CODE: snprintf(h, sizeof h, "%s", g_es ? "Por Internet: el código «VX-...» que te pase el anfitrión. A: escribirlo (si lo tienes copiado, ya sale puesto)."
                                                  : "Over the Internet: the \"VX-...\" code the host sends you. A: type it (if it is copied, it is already filled in)."); break;
#endif
    case RK_MANUAL: snprintf(h, sizeof h, "%s", g_es ? "Para unirte por IP (o por la IP de Tailscale del anfitrión para jugar por internet)." : "To join by IP (or by the host's Tailscale IP to play over the internet)."); break;
    case RK_PLAY: if (g_tab == 0 && g_mp_mode) { snprintf(h, sizeof h, g_es ? "Multijugador: %s. Cámbialo en la pestaña Multijugador." : "Multiplayer: %s. Change it in the Multiplayer tab.",
                                             g_mp_mode == 1 ? (g_es ? "crear partida" : "host a game") : (g_es ? "unirse a una partida" : "join a game")); } break;
    }
    if (h[0]) text_wrap(r, h, 64, by + bh + 12, LW - 128, 2, hc);
    const char *help = cr->kind == RK_NAME || cr->kind == RK_PASS || cr->kind == RK_SEARCH ? (g_es ? "Arriba/abajo elegir  A escribir  Start jugar  B salir" : "Up/down select  A type  Start play  B quit")
                     : cr->kind == RK_GAME || cr->kind == RK_MANUAL || cr->kind == RK_CODE ? (g_es ? "Arriba/abajo elegir  A unirse  B salir" : "Up/down select  A join  B quit")
                     : (g_es ? "Arriba/abajo elegir  Izq/der cambiar  A aceptar  Start jugar  B salir" : "Up/down select  Left/right change  A confirm  Start play  B quit");
    text(r, help, 64, LH - 34, 2, dim);
}
static int hit_main(const rowref_t *rows, int nr, int x, int y) {   // fila tocada (-1 ninguna; -2 / -3 pestaña 0 / 1) | tapped row
    for (int t = 0; t < 2; t++) if (x >= k_tab[t].x && x < k_tab[t].x + k_tab[t].w && y >= k_tab[t].y && y < k_tab[t].y + k_tab[t].h) return -2 - t;
    for (int i = 0; i < nr; i++) { if (rows[i].kind >= RK_PLAY || rows[i].y < 0 || rows[i].kind == RK_EMPTY) continue; if (y >= rows[i].y - 8 && y < rows[i].y - 8 + ROW_H) return i; }
    if (y >= PLAY_Y && y < PLAY_Y + PLAY_H) { if (x >= LW / 2 - 320 && x < LW / 2 - 20) return nr - 2; if (x >= LW / 2 + 20 && x < LW / 2 + 320) return nr - 1; }
    return -1;
}
static void search_preview(SDL_Renderer *r, const char *cur, int y) {   // mientras se escribe la búsqueda: cuántas partidas encajan | live match count
    char keep[sizeof g_mp_search]; snprintf(keep, sizeof keep, "%s", g_mp_search); snprintf(g_mp_search, sizeof g_mp_search, "%s", cur);
    char line[400] = ""; int n = 0; size_t L;
    for (int j = 0; j < g_ng; j++) if (game_passes(&g_g[j])) { char ti[200]; game_title(&g_g[j], ti, sizeof ti); L = strlen(line); if (n < 4) snprintf(line + L, sizeof line - L, "%s%s", n ? ", " : "", ti); n++; }
    snprintf(g_mp_search, sizeof g_mp_search, "%s", keep);
    char t[480]; snprintf(t, sizeof t, g_es ? "%d partida%s: %s" : "%d game%s: %s", n, n == 1 ? "" : "s", line); text_wrap(r, t, 64, y, LW - 128, 2, n ? C_GOLD : C_DIM);
}

int dm_launcher(const char *home) {
    const char *l = getenv("DM_LANG"); if (!l || !*l) l = getenv("LC_ALL"); if (!l || !*l) l = getenv("LANG");
    int gl = (getenv("DM_LANG") && *getenv("DM_LANG")) ? -1 : game_lang(home);
    g_es = gl >= 0 ? (gl == 2 || gl == 10) : (l && !strncmp(l, "es", 2));   // el idioma del juego manda; si aún no hay partida, el del sistema
    snprintf(g_cfg, sizeof g_cfg, "%s/launcher.cfg", home);
    cfg_load();
    int gi = opt_index("lang");
    #define LANG_ES() do { const char *v_ = k_opt[gi].val[g_sel[gi]]; if (*v_) g_es = !strcmp(v_, "2") || !strcmp(v_, "10"); } while (0)
    LANG_ES();   // el idioma elegido aquí manda también en el launcher | the language picked here also drives the launcher
    int li = opt_index("launcher");
    const char *force = getenv("DM_LAUNCHER"), *skip = getenv("DM_NO_LAUNCHER");
    int only_upd = 0;   // el lanzador estaba oculto y solo se abre para el aviso | the launcher was hidden and only opens for the notice
    const char *runsh = bundled_runsh(); int need_prep = runsh && !pack_ok(home);   // no hay juego preparado y sabemos prepararlo
    int need_refresh = runsh && !need_prep && !overlay_ok(home);   // paquete de otra versión: rehacerlo (sin pedir archivos) | pack from another build
    if (!need_prep && runsh) LOG("launcher: preparador incluido (%s)", runsh);
    if (skip && *skip == '1' && !need_prep && !need_refresh) { apply(); return 1; }
    { const char *nu = getenv("DM_NO_UPDATE"); int ui = opt_index("update");   // buscar actualizaciones mientras tanto | check for updates meanwhile
      if (runsh && !need_prep && g_sel[ui] == 0 && !(nu && *nu == '1')) SDL_DetachThread(SDL_CreateThread(upd_thread, "dm-update", NULL));
      else SDL_AtomicSet(&g_upd_done, 1); }
    SDL_Delay(150); SDL_PumpEvents();
    if (!need_prep && !need_refresh && !(force && *force == '1') && g_sel[li] == 1 && !held_select()) {
        // oculto: espera la respuesta como mucho 3 s; si hay versión nueva se enseña el aviso | hidden: wait up to 3 s; a new version shows the notice
        for (int t = 0; t < 60 && !SDL_AtomicGet(&g_upd_done); t++) SDL_Delay(50);
        if (!g_upd_tag[0]) { LOG("launcher: oculto (mantén Select para verlo)"); apply(); return 1; }
        LOG("launcher: oculto, pero hay una versión nueva: aviso"); only_upd = 1;
    }

    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    Uint32 wf = SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (g_sel[opt_index("window")] ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
    SDL_Window *w = SDL_CreateWindow("VorteX Inferno", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, LW, LH, wf);
    SDL_Renderer *r = w ? SDL_CreateRenderer(w, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC) : NULL;
    if (w && !r) r = SDL_CreateRenderer(w, -1, SDL_RENDERER_SOFTWARE);
    if (!r || !(g_font = font_atlas(r))) { LOG("launcher: no se pudo crear la ventana (%s); se arranca con lo guardado", SDL_GetError()); if (r) SDL_DestroyRenderer(r); if (w) SDL_DestroyWindow(w); apply(); return 1; }
    SDL_RenderSetLogicalSize(r, LW, LH);
    SDL_GameController *pads[8] = {0};
    for (int i = 0, k = 0; i < SDL_NumJoysticks() && k < 8; i++) if (SDL_IsGameController(i)) pads[k++] = SDL_GameControllerOpen(i);
    if (need_prep || need_refresh) {   // solo vuelve si se sale o falla | only returns on quit or failure
        if (need_prep) LOG("launcher: no hay paquete en %s/dm: pantalla Preparar juego (%s)", home, runsh);
        else LOG("launcher: el paquete es de otra versión: se rehace (%s)", runsh);
        prepare_ui(r, w, runsh, need_prep ? 0 : 2);
        for (int k = 0; k < 8; k++) if (pads[k]) SDL_GameControllerClose(pads[k]);
        if (g_font) { SDL_DestroyTexture(g_font); g_font = NULL; }
        SDL_DestroyRenderer(r); SDL_DestroyWindow(w); return 0;
    }
    int result = -1, stick = 0, upd_asked = 0; Uint32 stick_t = 0, t_start = SDL_GetTicks();
    { const char *pm = getenv("DM_PREP_MOVE"); if (runsh && pm && *pm == '1') prepare_ui(r, w, runsh, 1); }   // pruebas | tests
    { const char *ps = getenv("DM_SAVES_UI"); if (ps && *ps == '1') saves_ui(r, home); }   // pruebas | tests
    if (runsh) { char d[1024], n[200]; cfg_dest(d, sizeof d); dest_name(d, n, sizeof n);
                 snprintf(g_where, sizeof g_where, g_es ? "Instalado en: %s" : "Installed in: %s", n); }
    // Pruebas: DM_LAUNCHER_TAB=1 abre en Multijugador, DM_LAUNCHER_MPMODE=0/1/2 elige el modo, DM_LAUNCHER_SHOT=<bmp> guarda una captura
    // (DM_LAUNCHER_SHOT_MS=<ms> después), DM_LAUNCHER_OSKSHOT=<bmp> captura el teclado en pantalla, DM_LAUNCHER_AUTOJOIN=<bmp> se une a la
    // primera partida en curso (con DM_NET_PASS si tiene contraseña). | tests
    { const char *t = getenv("DM_LAUNCHER_TAB"); if (t && *t == '1') g_tab = 1; const char *m = getenv("DM_LAUNCHER_MPMODE"); if (m && *m) g_mp_mode = atoi(m) % 3; }
    const char *shot_path = getenv("DM_LAUNCHER_SHOT"), *aj = getenv("DM_LAUNCHER_AUTOJOIN"); int shot_ms = getenv("DM_LAUNCHER_SHOT_MS") ? atoi(getenv("DM_LAUNCHER_SHOT_MS")) : 0;
    if (aj && *aj) { g_tab = 1; g_mp_mode = 2; }
    { const char *es = getenv("DM_LAUNCHER_EDITSHOT"); if (es && *es) { addr_edit(r); result = 0; } }   // pruebas | tests
    { const char *os = getenv("DM_LAUNCHER_OSKSHOT"); if (os && *os) { char b[64] = "Lucía y Kiara"; text_edit(r, w, g_es ? "Nombre de la partida" : "Game name", "", b, sizeof b, DM_NET_NAME_MAX, NULL, NULL); result = 0; } }
    rowref_t rows[64]; int nr = 0, cur = 0, ckind[2] = {RK_PLAY, RK_MODE}, cidx[2] = {0, 0}, redraw = 1;   // cursor de cada pestaña (tipo + índice): se conserva al cambiar
    { const char *c = getenv("DM_LAUNCHER_ROW"); if (c && *c) ckind[1] = atoi(c); }   // pruebas: fila inicial de la pestaña Multijugador | tests
    while (result < 0) {
        SDL_Event e;
        if (!upd_asked && SDL_AtomicGet(&g_upd_done)) {   // aviso de actualización (una vez) | update notice (once)
            upd_asked = 1;
            if (g_upd_tag[0] && runsh) {
                int ud = upd_dialog(r); if (ud < 0) { result = 0; break; }
                if (ud > 0) { g_upd = 1; prepare_ui(r, w, runsh, 0); g_upd = 0; }   // si sale bien abre la versión nueva y no vuelve | on success it opens the new version
                if (only_upd) { result = 1; break; }   // lanzador oculto: a jugar | hidden launcher: play
                redraw = 1;
            }
        }
        if (g_tab == 1 && g_mp_mode == 2) { if (g_ds < 0) { disc_open(); redraw = 1; } if (disc_poll()) redraw = 1; } else if (g_ds >= 0) disc_close();
#ifdef VX_ONLINE
        { static int seen; int vs = SDL_AtomicGet(&g_vx_state); if (g_mp_mode == 1 && g_mp_public && vs == 0) vx_check_start(); if (vs != seen) { seen = vs; redraw = 1; } }
#endif
        if (g_flash[0] && SDL_GetTicks() - g_flash_t >= 5000) { g_flash[0] = 0; redraw = 1; }
        // filas de la pestaña y el cursor (por tipo e índice: la lista de partidas cambia sola) | rows and cursor (by kind and index)
        { int want = -1; if (ckind[g_tab] == RK_GAME) { int k = 0; for (int j = 0; j < g_ng; j++) if (game_passes(&g_g[j])) { if (j == cidx[g_tab]) { want = k; break; } k++; } }
          nr = build_rows(rows, want); cur = -1;
          for (int i = 0; i < nr && cur < 0; i++) if (rows[i].kind == ckind[g_tab] && rows[i].idx == cidx[g_tab]) cur = i;
          for (int i = 0; i < nr && cur < 0; i++) if (rows[i].kind == ckind[g_tab] && ckind[g_tab] != RK_GAME) cur = i;
          if (cur < 0) for (int i = 0; i < nr && cur < 0; i++) if (rows[i].kind == (ckind[g_tab] == RK_GAME ? RK_MANUAL : RK_PLAY)) cur = i;
          if (cur < 0) cur = nr - 2; ckind[g_tab] = rows[cur].kind; cidx[g_tab] = rows[cur].idx; }
        if (aj && *aj) for (int j = 0; j < g_ng; j++) if (g_g[j].ingame && net_compat(&g_g[j])) {   // pruebas: unirse a la primera partida en curso | tests
            draw_main(r, rows, nr, cur, pads[0]); shot(r, aj); char ti[200]; game_title(&g_g[j], ti, sizeof ti);
            result = join_game(r, w, g_g[j].ip, g_g[j].port, g_g[j].lock, ti); LOG("launcher: prueba: unirse a «%s» → %d", ti, result); break; }
        if (result >= 0) break;
        if (redraw) { draw_main(r, rows, nr, cur, pads[0]); SDL_RenderPresent(r); redraw = 0; }
        if (shot_path && *shot_path && SDL_GetTicks() - t_start >= (Uint32)shot_ms) { draw_main(r, rows, nr, cur, pads[0]); shot(r, shot_path); result = 0; break; }
        if (!SDL_WaitEventTimeout(&e, 50)) e.type = 0;
        int dir = 0, change = 0, act = 0, start = 0, tab = 0, hit = -1;
        switch (e.type) {
        case SDL_QUIT: result = 0; break;
        case SDL_CONTROLLERDEVICEADDED: for (int k = 0; k < 8; k++) if (!pads[k]) { pads[k] = SDL_GameControllerOpen(e.cdevice.which); break; } redraw = 1; break;
        case SDL_CONTROLLERBUTTONDOWN:
            switch (e.cbutton.button) {
            case SDL_CONTROLLER_BUTTON_DPAD_UP: dir = -1; break; case SDL_CONTROLLER_BUTTON_DPAD_DOWN: dir = 1; break;
            case SDL_CONTROLLER_BUTTON_DPAD_LEFT: change = -1; break; case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: change = 1; break;
            case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: tab = -1; break; case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: tab = 1; break;   // pestañas | tabs
            case SDL_CONTROLLER_BUTTON_A: act = 1; break; case SDL_CONTROLLER_BUTTON_START: start = 1; break;
            case SDL_CONTROLLER_BUTTON_BACK: if (runsh) { prepare_ui(r, w, runsh, 1); redraw = 1; } break;   // mover la instalación | move the install
            case SDL_CONTROLLER_BUTTON_Y: saves_ui(r, home); redraw = 1; break;   // partidas | saves
            case SDL_CONTROLLER_BUTTON_X: open_url(YT_URL); break;   // canal de YouTube | YouTube channel
            case SDL_CONTROLLER_BUTTON_B: if (rows[cur].kind == RK_QUIT) result = 0; else { cur = nr - 1; redraw = 1; } break;
            } break;
        case SDL_CONTROLLERAXISMOTION:
            if (e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY || e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTX) {
                int v = e.caxis.value, s = v > 20000 ? 1 : v < -20000 ? -1 : 0, ax = e.caxis.axis == SDL_CONTROLLER_AXIS_LEFTY ? 1 : 2;
                if (s && (stick != s * ax || SDL_GetTicks() - stick_t > 250)) { if (ax == 1) dir = s; else change = s; stick = s * ax; stick_t = SDL_GetTicks(); }
                if (!s && (stick == ax || stick == -ax)) stick = 0;
            } break;
        case SDL_KEYDOWN:
            switch (e.key.keysym.sym) {
            case SDLK_UP: dir = -1; break; case SDLK_DOWN: dir = 1; break; case SDLK_LEFT: change = -1; break; case SDLK_RIGHT: change = 1; break;
            case SDLK_RETURN: case SDLK_SPACE: act = 1; break; case SDLK_ESCAPE: result = 0; break;
            case SDLK_TAB: tab = (SDL_GetModState() & KMOD_SHIFT) ? -1 : 1; break;   // pestañas | tabs
            case SDLK_F2: if (runsh) { prepare_ui(r, w, runsh, 1); redraw = 1; } break;   // mover la instalación (antes Tab) | move the install (was Tab)
            case SDLK_p: saves_ui(r, home); redraw = 1; break;
            case SDLK_x: open_url(YT_URL); break;
            } break;
        case SDL_MOUSEBUTTONDOWN: case SDL_FINGERDOWN: {
            int x, y;
            if (e.type == SDL_FINGERDOWN) { int ww, wh; SDL_GetWindowSize(w, &ww, &wh); float lx, ly;
                SDL_RenderWindowToLogical(r, (int)(e.tfinger.x * ww), (int)(e.tfinger.y * wh), &lx, &ly); x = (int)lx; y = (int)ly; }
            else { if (e.button.which == SDL_TOUCH_MOUSEID) break; x = e.button.x; y = e.button.y; }
            if (y < 112 && x < 620) { open_url(YT_URL); break; }   // la línea «YouTube: RedVorteX-TV» | the YouTube line
            hit = hit_main(rows, nr, x, y);
            if (hit <= -2) { int t = -2 - hit; if (t != g_tab) { g_tab = t; redraw = 1; } }
            else if (hit >= 0) { cur = hit; act = 1; }
            redraw = 1; break; }
        case SDL_WINDOWEVENT: redraw = 1; break;
        }
        if (tab) { g_tab = (g_tab + tab + 2) % 2; redraw = 1; }
        if (dir) {   // arriba/abajo entre filas; pasada la última, JUGAR; desde JUGAR / SALIR, a la última (arriba) o la primera (abajo)
                     // up/down between rows; past the last one, PLAY; from PLAY / QUIT to the last (up) or the first (down)
            int last = nr - 3, i;
            if (rows[cur].kind >= RK_PLAY) { i = dir < 0 ? last : 0; while (i >= 0 && i <= last && rows[i].kind == RK_EMPTY) i += dir < 0 ? -1 : 1; if (i >= 0 && i <= last) cur = i; }
            else { i = cur + dir; while (i >= 0 && i <= last && rows[i].kind == RK_EMPTY) i += dir; cur = i < 0 || i > last ? nr - 2 : i; }
            redraw = 1;
        }
        int k = rows[cur].kind, ix = rows[cur].idx;
        if (change || (act && k != RK_NAME && k != RK_PASS && k != RK_SEARCH && k != RK_GAME && k != RK_MANUAL && k != RK_CODE && k < RK_PLAY)) {
            int d = change ? change : 1; redraw = 1;
            switch (k) {
            case RK_OPT: g_sel[ix] = (g_sel[ix] + d + k_opt[ix].n) % k_opt[ix].n; if (ix == gi) LANG_ES(); break;
            case RK_MODE: g_mp_mode = (g_mp_mode + d + 3) % 3; break;
            case RK_MINLVL: { int n = (int)(sizeof k_lvls / sizeof k_lvls[0]), j = 0; while (j < n - 1 && k_lvls[j] < g_mp_minlvl) j++; g_mp_minlvl = k_lvls[(j + d + n) % n]; break; }
            case RK_MAX: { int n = DM_NET_MAX_PLAYERS - 1; g_mp_max = 2 + ((g_mp_max - 2 + d) % n + n) % n; break; }
            case RK_KEEP: g_mp_keep = !g_mp_keep; break;
#ifdef VX_ONLINE
            case RK_PUBLIC:
                if (act && !change && g_mp_public && SDL_AtomicGet(&g_vx_state) == 2 && (g_vx_st.ok4 || g_vx_st.ok6)) {   // A con el código listo: copiarlo
                    SDL_SetClipboardText(g_vx_st.ok4 ? g_vx_st.code4 : g_vx_st.code6); snprintf(g_flash, sizeof g_flash, "%s", g_es ? "Código copiado." : "Code copied."); g_flash_t = SDL_GetTicks(); break; }
                g_mp_public = !g_mp_public;
                if (g_mp_public) vx_check_start();
                else if (SDL_AtomicGet(&g_vx_state) == 2) { SDL_AtomicSet(&g_vx_state, 0); SDL_Thread *t = SDL_CreateThread(vx_close_thread, "vxo", NULL); if (t) SDL_DetachThread(t); }
                break;
#endif
            case RK_DIFF: g_mp_diff = (g_mp_diff + d + 4) % 4; break;
            case RK_PLAY: case RK_QUIT: if (change) cur = change < 0 ? nr - 2 : nr - 1; break;
            }
        }
        if (act || start) {
            const char *ttl = NULL;
            if (k == RK_NAME && act) { ttl = g_es ? "Nombre de la partida" : "Game name";
                text_edit(r, w, ttl, g_es ? "Lo verán los demás en su lista. Vacío: «Partida de» y tu personaje." : "Others see it in their list. Empty: your character's name.", g_mp_name, sizeof g_mp_name, DM_NET_NAME_MAX, NULL, NULL); }
            else if (k == RK_PASS && act) { ttl = g_es ? "Contraseña de la partida" : "Game password";
                text_edit(r, w, ttl, g_es ? "Vacía = sin contraseña. Quien se una tendrá que escribirla." : "Empty = no password. Whoever joins must type it.", g_mp_pass, sizeof g_mp_pass, DM_NET_PASS_MAX, NULL, NULL); }
            else if (k == RK_SEARCH && act) { ttl = g_es ? "Buscar partida" : "Search games";
                text_edit(r, w, ttl, g_es ? "Por el nombre de la partida o del personaje (sin mayúsculas ni tildes)." : "By game or character name (case and accents ignored).", g_mp_search, sizeof g_mp_search, DM_NET_NAME_MAX, disc_poll, search_preview); }
            else if (k == RK_GAME) { const netgame_t *t = &g_g[ix]; char ti[200]; game_title(t, ti, sizeof ti);
                if (!net_compat(t)) { snprintf(g_flash, sizeof g_flash, g_es ? "Esa partida es de otra versión (%s); la tuya es la %s. Actualizad los dos a la misma." : "That game is another version (%s); yours is %s. Update both to the same one.", t->ver[0] ? t->ver : "?", DM_VORTEX_VERSION); g_flash_t = SDL_GetTicks(); }
                else if (t->busy) { snprintf(g_flash, sizeof g_flash, "%s", g_es ? "Esa partida está llena." : "That game is full."); g_flash_t = SDL_GetTicks(); }
                else if (join_game(r, w, t->ip, t->port, t->lock, ti)) result = 1; }
            else if (k == RK_MANUAL) { if (addr_edit(r)) { int o[4], port; addr_parse(g_net_addr, o, &port); char ip[32]; snprintf(ip, sizeof ip, "%d.%d.%d.%d", o[0], o[1], o[2], o[3]);
                    if (join_game(r, w, ip, port, 0, g_net_addr)) result = 1; } }
#ifdef VX_ONLINE
            else if (k == RK_CODE && act) {
                if (SDL_HasClipboardText()) { char *cb = SDL_GetClipboardText(); uint8_t ip6[16]; int pt; if (cb && vxo_code_read(cb, ip6, &pt)) snprintf(g_net_code, sizeof g_net_code, "%s", cb); SDL_free(cb); }
                if (text_edit(r, w, g_es ? "Código de partida" : "Game code", g_es ? "El que te pasó el anfitrión (VX-...). Mayúsculas y guiones dan igual. También IP:puerto o un nombre." : "The one the host sent you (VX-...). Case and dashes don't matter. IP:port or a name also work.",
                              g_net_code, sizeof g_net_code, 64, NULL, NULL) && *g_net_code)
                    if (join_game(r, w, g_net_code, -1, 0, g_net_code)) result = 1; }
#endif
            else if (k == RK_QUIT && act) result = 0;
            else if (k == RK_PLAY || start) {   // JUGAR / Start
                if (g_mp_mode != 2) result = 1;
                else {   // «Unirse»: hay que elegir partida; se lleva al jugador a la lista | "Join": a game must be picked; go to the list
                    ckind[g_tab] = k; cidx[g_tab] = ix; g_tab = 1; ckind[1] = RK_MANUAL; cidx[1] = 0;
                    for (int j = 0; j < g_ng; j++) if (game_passes(&g_g[j])) { ckind[1] = RK_GAME; cidx[1] = j; break; }
                    snprintf(g_flash, sizeof g_flash, "%s", g_es ? "Elige una partida de la lista (o la dirección manual) y pulsa A para unirte." : "Pick a game from the list (or the manual address) and press A to join.");
                    g_flash_t = SDL_GetTicks(); tab = 1; } }
            (void)ttl; redraw = 1;
        }
        if (!tab && cur >= 0 && cur < nr) { ckind[g_tab] = rows[cur].kind; cidx[g_tab] = rows[cur].idx; }
    }
    disc_close(); cfg_save();
#ifdef VX_ONLINE   // no se juega como anfitrión abierto a Internet: cerrar lo que se abrió en el router para enseñar el código | close the router port if unused
    if (SDL_AtomicGet(&g_vx_state) == 2 && !(result == 1 && g_mp_mode == 1 && g_mp_public)) { LOG("launcher: online: cierro el puerto del router (no se usa)"); vxo_close(4000, &g_vx_map); }
#endif
    for (int k = 0; k < 8; k++) if (pads[k]) SDL_GameControllerClose(pads[k]);
    SDL_DestroyTexture(g_font); g_font = NULL; SDL_DestroyRenderer(r); SDL_DestroyWindow(w);
    if (result == 1) apply();
    LOG("launcher: %s", result == 1 ? "jugar" : "salir");
    return result;
}
