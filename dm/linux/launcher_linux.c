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
#include "font8x8/font8x8_latin.h"
#include "save_transfer.h"
#include <SDL2/SDL.h>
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

#define NV 8
typedef struct {
    const char *key, *es, *en, *hint_es, *hint_en;
    int n, def;
    const char *ves[NV], *ven[NV], *val[NV];
} opt_t;

// val：交给宿主的值；空串 = 不设（用宿主缺省）| val: the value handed to the host; empty = not set (host default)
static const opt_t k_opt[] = {
    { "net", "Multijugador", "Multiplayer",
      "Crear: tu partida se anuncia en la red local y otros pueden unirse (puerto 4000). Unirse: al pulsar Jugar eliges la partida.",
      "Host: your game is announced on the local network and others can join (port 4000). Join: when you press Play you pick the game.",
      3, 0, { "No", "Crear partida", "Unirse" }, { "No", "Host a game", "Join a game" }, { "", "host", "join" } },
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
    { "deadzone", "Zona muerta sticks", "Stick deadzone",
      "Súbela si el personaje se mueve solo; bájala si al stick le cuesta reaccionar.",
      "Raise it if the character moves on its own; lower it if the stick feels slow to react.",
      5, 2, { "5 %", "10 %", "15 %", "20 %", "25 %" }, { "5%", "10%", "15%", "20%", "25%" }, { "5", "10", "", "20", "25" } },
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
enum { NOPT = sizeof k_opt / sizeof k_opt[0], ROW_PLAY = NOPT, ROW_QUIT = NOPT + 1, NROW = NOPT + 2 };
static const char *k_env[NOPT] = { NULL, "DM_GAME_LANG", "DM_GAME_RES", "DM_3D_SCALE", "DM_PRESENT_HZ", "DM_PAD_DEADZONE", "DM_PAD_GLYPH", "DM_VOICE", "DM_LINUX_TOUCH", "DM_WINDOWED", NULL, NULL };

static int g_sel[NOPT], g_es;
static char g_where[200];   // «Instalado en: …» en la cabecera (solo si se puede mover: hay run.sh) | header "Installed in: …" (only when it can be moved)
static char g_cfg[1200];
static char g_net_addr[64] = "192.168.1.2:4000";   // última dirección manual de «Unirse» | last manual address for "Join"

static void cfg_load(void) {
    for (int i = 0; i < NOPT; i++) g_sel[i] = k_opt[i].def;
    FILE *f = fopen(g_cfg, "r"); if (!f) return;
    char line[256];
    while (fgets(line, sizeof line, f)) {
        char *eq = strchr(line, '='); if (!eq) continue; *eq = 0;
        if (!strcmp(line, "net")) continue;   // el multijugador no se recuerda: siempre empieza en «No» | multiplayer is not remembered: always starts at "No"
        if (!strcmp(line, "net_addr")) { snprintf(g_net_addr, sizeof g_net_addr, "%s", eq + 1); g_net_addr[strcspn(g_net_addr, "\r\n")] = 0; continue; }
        for (int i = 0; i < NOPT; i++) if (!strcmp(line, k_opt[i].key)) { int v = atoi(eq + 1); if (v >= 0 && v < k_opt[i].n) g_sel[i] = v; }
    }
    fclose(f);
}
static void cfg_save(void) {
    FILE *f = fopen(g_cfg, "w"); if (!f) { LOG("launcher: no se pudo guardar %s", g_cfg); return; }
    for (int i = 0; i < NOPT; i++) fprintf(f, "%s=%d\n", k_opt[i].key, g_sel[i]);
    if (*g_net_addr) fprintf(f, "net_addr=%s\n", g_net_addr);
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
    { int ni = opt_index("net"); if (!strcmp(k_opt[ni].val[g_sel[ni]], "host") && !getenv("DM_NET_HOST")) setenv("DM_NET_HOST", "4000", 1); }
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
enum { LW = 1280, LH = 720, ROW_Y = 128, ROW_H = 34 };
static int row_y(int row) { return row < NOPT ? ROW_Y + row * ROW_H : ROW_Y + NOPT * ROW_H + 24; }   // JUGAR y SALIR en la misma fila | PLAY and QUIT share one row
static void local_ips(char *o, size_t n);
static void draw(SDL_Renderer *r, int cur) {
    const SDL_Color gold = {212, 162, 76, 255}, white = {235, 228, 214, 255}, grey = {150, 140, 128, 255}, dim = {110, 100, 90, 255};
    SDL_SetRenderDrawColor(r, 18, 10, 9, 255); SDL_RenderClear(r);
    SDL_SetRenderDrawColor(r, 60, 14, 12, 255); SDL_Rect band = {0, 0, LW, 112}; SDL_RenderFillRect(r, &band);
    text(r, "VORTEX INFERNO", 60, 30, 5, gold);
    { const char *hk = *g_where ? (g_es ? "X: YouTube   Y: partidas   Select: ubicación" : "X: YouTube   Y: saves   Select: location") : (g_es ? "X: YouTube   Y: partidas" : "X: YouTube   Y: saves");
      text(r, hk, LW - 64 - text_w(hk, 2), 40, 2, grey); }
    { const SDL_Color yt = {230, 70, 60, 255}; char v[64]; snprintf(v, sizeof v, "v%s  -  ", DM_VORTEX_VERSION);
      text(r, v, 64, 80, 2, grey); text(r, "YouTube: RedVorteX-TV", 64 + text_w(v, 2), 80, 2, yt); }   // tocar aquí o X abre el canal | tap here or X opens the channel
    if (*g_where) text(r, g_where, LW - 64 - text_w(g_where, 2), 80, 2, grey);
    for (int i = 0; i < NOPT; i++) {
        int y = row_y(i);
        if (i == cur) { SDL_SetRenderDrawColor(r, 70, 30, 22, 255); SDL_Rect hl = {40, y - 8, LW - 80, ROW_H - 6}; SDL_RenderFillRect(r, &hl); }
        text(r, g_es ? k_opt[i].es : k_opt[i].en, 64, y, 3, i == cur ? white : grey);
        const char *v = g_es ? k_opt[i].ves[g_sel[i]] : k_opt[i].ven[g_sel[i]];
        char vb[96]; snprintf(vb, sizeof vb, "< %s >", v);
        int w = text_w(vb, 3); text(r, vb, LW - 64 - w, y, 3, i == cur ? gold : white);
    }
    int by = row_y(ROW_PLAY), bw = 300, bh = 56;
    const char *lp = g_es ? "JUGAR" : "PLAY", *lq = g_es ? "SALIR" : "QUIT";
    SDL_Rect bp = {LW / 2 - bw - 20, by, bw, bh}, bq = {LW / 2 + 20, by, bw, bh};
    SDL_SetRenderDrawColor(r, cur == ROW_PLAY ? 150 : 80, cur == ROW_PLAY ? 40 : 24, 24, 255); SDL_RenderFillRect(r, &bp);
    SDL_SetRenderDrawColor(r, cur == ROW_QUIT ? 90 : 45, cur == ROW_QUIT ? 80 : 40, cur == ROW_QUIT ? 72 : 36, 255); SDL_RenderFillRect(r, &bq);
    text(r, lp, bp.x + (bw - text_w(lp, 4)) / 2, by + 12, 4, white);
    text(r, lq, bq.x + (bw - text_w(lq, 4)) / 2, by + 12, 4, white);
    if (cur < NOPT && !strcmp(k_opt[cur].key, "net") && g_sel[cur] == 1) {   // crear partida: enseñar la IP local para quien se una a mano | host: show the local IP for manual joins
        char ips[160]; local_ips(ips, sizeof ips); char h[300]; snprintf(h, sizeof h, g_es ? "Tu partida se anuncia en la red local. Para unirse a mano: %s (puerto 4000)." : "Your game is announced on the local network. To join manually: %s (port 4000).", ips);
        text_wrap(r, h, 64, by + bh + 22, LW - 128, 2, grey); }
    else if (cur < NOPT) text_wrap(r, g_es ? k_opt[cur].hint_es : k_opt[cur].hint_en, 64, by + bh + 22, LW - 128, 2, grey);
    text(r, g_es ? "Arriba/abajo elegir  Izq/der cambiar  A aceptar  Start jugar  B salir"
                 : "Up/down select  Left/right change  A confirm  Start play  B quit", 64, LH - 34, 2, dim);
    SDL_RenderPresent(r);
}
static int hit_row(int x, int y) {
    for (int i = 0; i < NOPT; i++) if (y >= row_y(i) - 8 && y < row_y(i) - 8 + ROW_H) return i;
    int by = row_y(ROW_PLAY);
    if (y >= by && y < by + 56) { if (x >= LW / 2 - 320 && x < LW / 2 - 20) return ROW_PLAY; if (x >= LW / 2 + 20 && x < LW / 2 + 320) return ROW_QUIT; }
    return -1;
}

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
static void draw_run(SDL_Renderer *r, int state, Uint32 t0, int cancel_armed) {   // state 0 en marcha, 1 listo, 2 error | 0 running, 1 done, 2 failed
    frame(r, state == 1 ? (g_es ? "¡Hecho!" : "Done!") : state == 2 ? (g_es ? "Algo ha fallado" : "Something failed") : (g_es ? "Trabajando..." : "Working..."),
          g_es ? "No apagues la consola ni cierres esta ventana" : "Do not turn off the device or close this window");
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
static int dlc_ok(void) { const char *h = getenv("HOME"); char p[1100]; snprintf(p, sizeof p, "%s/dm-work/data/switch/3.4.95035/dlc-warlock.ok", h ? h : ""); return !access(p, R_OK); }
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
        if (stage == ST_DEST && g_upd) break;   // actualizar: el mismo sitio de siempre | update: same place as now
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
    const char *dest = g_dst[dcur].path;
    if (move && !strcmp(dest, cfgd)) return 0;   // mismo sitio: nada que hacer | same place: nothing to do
    if (g_upd && !need_dlc) goto run;   // ya se confirmó en el aviso | already confirmed in the notice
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
    LOG("launcher: %s — %s | %s | %s | %s → %s", move ? "mover" : g_upd ? "actualizar" : "preparar", sel[0] ? sel[0] : "-", sel[1] ? sel[1] : "-", sel[2] ? sel[2] : "-", sel[3] ? sel[3] : "-", dest);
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

// ---- Multijugador: «Unirse» (lista de partidas anunciadas en la red local + dirección manual) | Multiplayer: "Join" screen ----
static void local_ips(char *o, size_t n) {   // IPv4 de las interfaces activas, sin la de bucle | IPv4 of active interfaces, without loopback
    o[0] = 0; struct ifaddrs *ia, *p; if (getifaddrs(&ia)) { snprintf(o, n, "?"); return; }
    for (p = ia; p; p = p->ifa_next) if (p->ifa_addr && p->ifa_addr->sa_family == AF_INET && (p->ifa_flags & IFF_UP) && !(p->ifa_flags & IFF_LOOPBACK)) {
        char a[32]; inet_ntop(AF_INET, &((struct sockaddr_in *)p->ifa_addr)->sin_addr, a, sizeof a); size_t l = strlen(o); snprintf(o + l, n - l, "%s%s", l ? ", " : "", a); }
    freeifaddrs(ia); if (!o[0]) snprintf(o, n, g_es ? "sin red" : "no network");
}
typedef struct { char ip[32], name[17], plat[16], ver[32]; int port, ingame, ely, busy, proto; Uint32 seen; } netgame_t;
// ¿Se puede jugar con ella? mismo protocolo del puente y misma versión de VorteX Inferno | same bridge protocol and same VorteX Inferno version
static int net_compat(const netgame_t *t) { return t->proto == DM_NET_PROTO && !strcmp(t->ver, DM_VORTEX_VERSION); }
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
// Devuelve 1 con DM_NET_JOIN puesto, 0 = volver a las opciones | returns 1 with DM_NET_JOIN set, 0 = back to the options
static int join_ui(SDL_Renderer *r) {
    int s = socket(AF_INET, SOCK_DGRAM, 0), one = 1; netgame_t g[8]; int ng = 0, cur = 0, stick = 0, res = -1; Uint32 st = 0, tq = 0;
    if (s >= 0) { setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one); setsockopt(s, SOL_SOCKET, SO_BROADCAST, &one, sizeof one);
        struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(4001), .sin_addr.s_addr = htonl(INADDR_ANY)};
        if (bind(s, (struct sockaddr *)&a, sizeof a)) { LOG("launcher: no puedo escuchar anuncios en el puerto 4001 (errno %d)", errno); close(s); s = -1; } else fcntl(s, F_SETFL, O_NONBLOCK); }
    const SDL_Color gold = {212, 162, 76, 255}, white = {235, 228, 214, 255}, grey = {150, 140, 128, 255}, dim = {110, 100, 90, 255};
    while (res < 0) {
        char m[160]; struct sockaddr_in from; socklen_t fl = sizeof from; ssize_t k;
        // Pregunta «VXIN?» cada segundo (difusión a 255.255.255.255 y a la de cada interfaz): los anfitriones contestan con su anuncio
        // directamente a esta IP y puerto, que no se pierde como la difusión (docs/MULTIJUGADOR.md). | "VXIN?" query every second; hosts reply unicast
        if (s >= 0 && SDL_GetTicks() - tq >= 1000) { tq = SDL_GetTicks();
            struct sockaddr_in d = {.sin_family = AF_INET, .sin_port = htons(4001), .sin_addr.s_addr = htonl(INADDR_BROADCAST)};
            sendto(s, "VXIN?", 5, 0, (struct sockaddr *)&d, sizeof d); d.sin_addr.s_addr = htonl(INADDR_LOOPBACK); sendto(s, "VXIN?", 5, 0, (struct sockaddr *)&d, sizeof d);
            struct ifaddrs *ifs = NULL;
            if (!getifaddrs(&ifs)) { for (struct ifaddrs *i = ifs; i; i = i->ifa_next) {
                    if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || !(i->ifa_flags & IFF_UP) || (i->ifa_flags & IFF_LOOPBACK) || !(i->ifa_flags & IFF_BROADCAST) || !i->ifa_broadaddr) continue;
                    d.sin_addr = ((struct sockaddr_in *)i->ifa_broadaddr)->sin_addr; sendto(s, "VXIN?", 5, 0, (struct sockaddr *)&d, sizeof d); }
                freeifaddrs(ifs); } }
        while (s >= 0 && (k = recvfrom(s, m, sizeof m - 1, 0, (struct sockaddr *)&from, &fl)) > 0) {
            m[k] = 0; netgame_t t = {0}; char *f[9]; int nf = 0; for (char *q = m; q && nf < 9; ) { f[nf++] = q; q = strchr(q, '|'); if (q) *q++ = 0; }   // campos vacíos cuentan (personaje sin nombre)
            if (nf < 6 || strcmp(f[0], "VXIN")) continue;
            t.proto = atoi(f[1]); t.port = atoi(f[2]); t.ingame = atoi(f[3]); t.ely = atoi(f[4]); t.busy = atoi(f[5]); if (nf > 6) snprintf(t.name, sizeof t.name, "%s", f[6]); if (nf > 7) snprintf(t.plat, sizeof t.plat, "%s", f[7]); if (nf > 8) snprintf(t.ver, sizeof t.ver, "%s", f[8]);
            inet_ntop(AF_INET, &from.sin_addr, t.ip, sizeof t.ip); t.seen = SDL_GetTicks(); int lo = !strncmp(t.ip, "127.", 4), j;
            for (j = 0; j < ng; j++) if (g[j].port == t.port && !strcmp(g[j].name, t.name) && (!strcmp(g[j].ip, t.ip) || lo || !strncmp(g[j].ip, "127.", 4))) break;   // la misma partida por bucle y por la red: una sola fila, con la IP de red
            if (j < ng) { if (lo && strncmp(g[j].ip, "127.", 4)) snprintf(t.ip, sizeof t.ip, "%s", g[j].ip); g[j] = t; } else if (ng < 8) g[ng++] = t; }
        // dejó de anunciarse: 10 s sin oírla (el anuncio sale cada segundo; con 4 s, cuatro paquetes perdidos la hacían parpadear). Android usa lo mismo.
        // stopped announcing: 10 s without hearing it (with 4 s, four lost packets made it flicker). Android uses the same value.
        for (int j = 0; j < ng; j++) if (SDL_GetTicks() - g[j].seen > 10000) { g[j] = g[--ng]; j--; }
        int nrow = ng + 2; if (cur >= nrow) cur = nrow - 1;
        SDL_SetRenderDrawColor(r, 18, 10, 9, 255); SDL_RenderClear(r);
        SDL_SetRenderDrawColor(r, 60, 14, 12, 255); SDL_Rect band = {0, 0, LW, 112}; SDL_RenderFillRect(r, &band);
        text(r, g_es ? "UNIRSE A UNA PARTIDA" : "JOIN A GAME", 60, 30, 5, gold);
        { char sub[120]; snprintf(sub, sizeof sub, g_es ? "Partidas en tu red local (se actualiza sola)  -  tu versión: %s" : "Games on your local network (updates by itself)  -  your version: %s", DM_VORTEX_VERSION);
          text(r, sub, 64, 80, 2, grey); }
        if (!ng) text(r, g_es ? "Buscando partidas..." : "Looking for games...", 64, 140, 3, dim);
        for (int j = 0; j < nrow; j++) {
            int y = 140 + (ng ? 0 : 40) + j * 44; char row[200]; SDL_Color c = j == cur ? white : grey; if (j < ng && !net_compat(&g[j])) c = dim;
            if (j < ng) { const netgame_t *t = &g[j];
                snprintf(row, sizeof row, "%s  -  %s%s%s", t->name[0] ? t->name : (g_es ? "(sin personaje)" : "(no character)"), t->ely ? "Elysium" : (g_es ? "normal" : "normal"),
                         !t->ingame ? (g_es ? "  (aún no ha entrado)" : "  (not in game yet)") : t->busy ? (g_es ? "  (llena)" : "  (full)") : "", ""); if (!net_compat(t)) { size_t L = strlen(row); snprintf(row + L, sizeof row - L, g_es ? "  (otra versión: %s)" : "  (other version: %s)", t->ver[0] ? t->ver : (g_es ? "antigua" : "old")); } }
            else if (j == ng) snprintf(row, sizeof row, g_es ? "Dirección manual: %s" : "Manual address: %s", g_net_addr);
            else snprintf(row, sizeof row, "%s", g_es ? "Volver" : "Back");
            if (j == cur) { SDL_SetRenderDrawColor(r, 70, 30, 22, 255); SDL_Rect hl = {40, y - 8, LW - 80, 40}; SDL_RenderFillRect(r, &hl); }
            text(r, row, 64, y, 3, c);
            if (j < ng) { char ip[48]; snprintf(ip, sizeof ip, "%s:%d", g[j].ip, g[j].port); text(r, ip, LW - 64 - text_w(ip, 2), y + 4, 2, dim); } }
        text(r, g_es ? "Arriba/abajo elegir  A unirse / editar  B volver" : "Up/down select  A join / edit  B back", 64, LH - 34, 2, dim);
        { const char *aj = getenv("DM_LAUNCHER_AUTOJOIN");   // pruebas: en cuanto hay una partida en curso, captura la lista y se une a ella | tests
          if (aj && *aj && ng && g[0].ingame && net_compat(&g[0])) { shot(r, aj); char j[64]; snprintf(j, sizeof j, "%s:%d", g[0].ip, g[0].port); setenv("DM_NET_JOIN", j, 1); res = 1; LOG("launcher: prueba: me uno a %s (%s)", j, g[0].name); continue; } }
        SDL_RenderPresent(r);
        SDL_Event e; if (!SDL_WaitEventTimeout(&e, 250)) continue; int a = ui_action(&e, &stick, &st);
        if (a == 9) res = 0; else if (a == 6) res = 0;
        else if (a == 1) cur = (cur + nrow - 1) % nrow; else if (a == 2) cur = (cur + 1) % nrow;
        else if (a == 5 || a == 7) {
            if (cur < ng && !net_compat(&g[cur])) ;   // otra versión: no se puede unir (el anfitrión la rechazaría igual) | other version: can't join
            else if (cur < ng) { char j[64]; snprintf(j, sizeof j, "%s:%d", g[cur].ip, g[cur].port); setenv("DM_NET_JOIN", j, 1); res = 1; }
            else if (cur == ng) { if (addr_edit(r)) { setenv("DM_NET_JOIN", g_net_addr, 1); res = 1; } }
            else res = 0; }
    }
    if (s >= 0) close(s);
    return res;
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
    if (!need_prep && runsh) LOG("launcher: preparador incluido (%s)", runsh);
    if (skip && *skip == '1' && !need_prep) { apply(); return 1; }
    { const char *nu = getenv("DM_NO_UPDATE"); int ui = opt_index("update");   // buscar actualizaciones mientras tanto | check for updates meanwhile
      if (runsh && !need_prep && g_sel[ui] == 0 && !(nu && *nu == '1')) SDL_DetachThread(SDL_CreateThread(upd_thread, "dm-update", NULL));
      else SDL_AtomicSet(&g_upd_done, 1); }
    SDL_Delay(150); SDL_PumpEvents();
    if (!need_prep && !(force && *force == '1') && g_sel[li] == 1 && !held_select()) {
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
    if (need_prep) {   // solo vuelve si se sale o falla | only returns on quit or failure
        LOG("launcher: no hay paquete en %s/dm: pantalla Preparar juego (%s)", home, runsh);
        prepare_ui(r, w, runsh, 0);
        for (int k = 0; k < 8; k++) if (pads[k]) SDL_GameControllerClose(pads[k]);
        if (g_font) { SDL_DestroyTexture(g_font); g_font = NULL; }
        SDL_DestroyRenderer(r); SDL_DestroyWindow(w); return 0;
    }
    int cur = ROW_PLAY, result = -1, stick = 0, upd_asked = 0; Uint32 stick_t = 0;
    { const char *pm = getenv("DM_PREP_MOVE"); if (runsh && pm && *pm == '1') prepare_ui(r, w, runsh, 1); }   // pruebas | tests
    { const char *ps = getenv("DM_SAVES_UI"); if (ps && *ps == '1') saves_ui(r, home); }   // pruebas | tests
    if (runsh) { char d[1024], n[200]; cfg_dest(d, sizeof d); dest_name(d, n, sizeof n);
                 snprintf(g_where, sizeof g_where, g_es ? "Instalado en: %s" : "Installed in: %s", n); }
    draw(r, cur);
    const char *shot = getenv("DM_LAUNCHER_SHOT");   // 测试：画一帧存成 BMP 就退出 | testing: save one frame as BMP and quit
    if (shot && *shot) { draw(r, 0); int ww = 0, wh = 0; SDL_GetRendererOutputSize(r, &ww, &wh);
        SDL_Surface *ss = SDL_CreateRGBSurfaceWithFormat(0, ww, wh, 32, SDL_PIXELFORMAT_ARGB8888);
        SDL_RenderSetLogicalSize(r, 0, 0);
        if (ss && !SDL_RenderReadPixels(r, NULL, SDL_PIXELFORMAT_ARGB8888, ss->pixels, ss->pitch)) SDL_SaveBMP(ss, shot);
        else LOG("launcher: captura fallida %dx%d: %s", ww, wh, SDL_GetError());
        if (ss) SDL_FreeSurface(ss); result = 0; }
    { const char *es = getenv("DM_LAUNCHER_EDITSHOT"); if (es && *es) { addr_edit(r); result = 0; } }   // pruebas | tests
    { const char *aj = getenv("DM_LAUNCHER_AUTOJOIN"); if (aj && *aj) { g_sel[opt_index("net")] = 2; if (join_ui(r)) result = 1; } }   // pruebas | tests
    while (result < 0) {
        SDL_Event e; int redraw = 0;
        if (!upd_asked && SDL_AtomicGet(&g_upd_done)) {   // aviso de actualización (una vez) | update notice (once)
            upd_asked = 1;
            if (g_upd_tag[0] && runsh) {
                int ud = upd_dialog(r); if (ud < 0) { result = 0; break; }
                if (ud > 0) { g_upd = 1; prepare_ui(r, w, runsh, 0); g_upd = 0; }   // si sale bien abre la versión nueva y no vuelve | on success it opens the new version
                if (only_upd) { result = 1; break; }   // lanzador oculto: a jugar | hidden launcher: play
                draw(r, cur);
            }
        }
        if (!SDL_WaitEventTimeout(&e, 50)) e.type = 0;
        int dir = 0, change = 0, act = 0;
        switch (e.type) {
        case SDL_QUIT: result = 0; break;
        case SDL_CONTROLLERDEVICEADDED: for (int k = 0; k < 8; k++) if (!pads[k]) { pads[k] = SDL_GameControllerOpen(e.cdevice.which); break; } break;
        case SDL_CONTROLLERBUTTONDOWN:
            switch (e.cbutton.button) {
            case SDL_CONTROLLER_BUTTON_DPAD_UP: dir = -1; break; case SDL_CONTROLLER_BUTTON_DPAD_DOWN: dir = 1; break;
            case SDL_CONTROLLER_BUTTON_DPAD_LEFT: change = -1; break; case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: change = 1; break;
            case SDL_CONTROLLER_BUTTON_A: act = 1; break; case SDL_CONTROLLER_BUTTON_START: result = 1; break;
            case SDL_CONTROLLER_BUTTON_BACK: if (runsh) { prepare_ui(r, w, runsh, 1); redraw = 1; } break;   // mover la instalación | move the install
            case SDL_CONTROLLER_BUTTON_Y: saves_ui(r, home); redraw = 1; break;   // partidas | saves
            case SDL_CONTROLLER_BUTTON_X: open_url(YT_URL); break;   // canal de YouTube | YouTube channel
            case SDL_CONTROLLER_BUTTON_B: if (cur == ROW_QUIT) result = 0; else cur = ROW_QUIT, redraw = 1; break;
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
            case SDLK_TAB: if (runsh) { prepare_ui(r, w, runsh, 1); redraw = 1; } break;
            case SDLK_p: saves_ui(r, home); redraw = 1; break;
            case SDLK_x: open_url(YT_URL); break;
            } break;
        case SDL_MOUSEBUTTONDOWN: case SDL_FINGERDOWN: {
            int x, y;
            if (e.type == SDL_FINGERDOWN) { int ww, wh; SDL_GetWindowSize(w, &ww, &wh); float lx, ly;
                SDL_RenderWindowToLogical(r, (int)(e.tfinger.x * ww), (int)(e.tfinger.y * wh), &lx, &ly); x = (int)lx; y = (int)ly; }
            else { if (e.button.which == SDL_TOUCH_MOUSEID) break; x = e.button.x; y = e.button.y; }
            if (y < 112 && x < 620) { open_url(YT_URL); break; }   // la línea «YouTube: RedVorteX-TV» | the YouTube line
            int h = hit_row(x, y); if (h >= 0) { cur = h; act = 1; }
            redraw = 1; break; }
        case SDL_WINDOWEVENT: redraw = 1; break;
        }
        if (dir) {   // 上下：选项之间走；最后一项往下到 JUGAR，JUGAR / SALIR 往上回最后一项、往下回第一项
                     // up/down: move between options; down from the last goes to PLAY, PLAY / QUIT go up to the last option and down to the first
            if (cur >= NOPT) cur = dir < 0 ? NOPT - 1 : 0;
            else cur = cur + dir < 0 ? ROW_PLAY : cur + dir >= NOPT ? ROW_PLAY : cur + dir;
            redraw = 1;
        }
        if (change) {
            if (cur < NOPT) { g_sel[cur] = (g_sel[cur] + change + k_opt[cur].n) % k_opt[cur].n; if (cur == gi) LANG_ES(); redraw = 1; }
            else { cur = change < 0 ? ROW_PLAY : ROW_QUIT; redraw = 1; }
        }
        if (act) {
            if (cur < NOPT) { g_sel[cur] = (g_sel[cur] + 1) % k_opt[cur].n; if (cur == gi) LANG_ES(); redraw = 1; }
            else result = cur == ROW_PLAY;
        }
        if (result == 1) { int ni = opt_index("net");   // «Unirse»: elegir la partida antes de arrancar; volver = seguir en las opciones
            if (!strcmp(k_opt[ni].val[g_sel[ni]], "join") && !getenv("DM_NET_JOIN") && !join_ui(r)) { result = -1; redraw = 1; } }
        if (redraw && result < 0) draw(r, cur);
    }
    cfg_save();
    for (int k = 0; k < 8; k++) if (pads[k]) SDL_GameControllerClose(pads[k]);
    SDL_DestroyTexture(g_font); g_font = NULL; SDL_DestroyRenderer(r); SDL_DestroyWindow(w);
    if (result == 1) apply();
    LOG("launcher: %s", result == 1 ? "jugar" : "salir");
    return result;
}
