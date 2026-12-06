// SPDX-License-Identifier: MIT
// Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
// Linux 入口（DM_LINUX，ARM64 掌机 / 桌面；AppImage 见 dm/linux/README.md）：对应安卓的 jni_android.c + DmActivity.java。
//   主线程：SDL 窗口与事件（手柄、键盘、触屏、窗口尺寸），宿主线程：Vulkan 初始化后跑 dm_main（客体在它上面跑，同安卓）。
//   目录（DM_HOME，缺省按下面的顺序找）：
//     <DM_HOME>/dm/      导入包（vortex_android.py --target linux 做的 linux/dm：out/ shaders/ overlay/ overlay_variants/ derived.tsv pack_info.txt），可选 env
//     <DM_HOME>/data/    游戏资源（Switch 版 RomFS/data 整个拷过来：.data 档案与 .build.config）；DM_GAME_DATA 可指到别处
//     <DM_HOME>/romfs/   宿主建的链接（romfs/data/* → data/*），save/、temp/ 存档与临时文件，boot.log 日志
//   DM_HOME 缺省：~/.config/vortex-inferno/ubicacion 的 DM_HOME；AppImage 旁边的「VorteX Inferno」文件夹（便携）；~/Games/VorteX-Inferno/VorteX Inferno；否则 $XDG_DATA_HOME/vortex-inferno。
// Linux entry point (DM_LINUX, ARM64 handhelds / desktops; AppImage: see dm/linux/README.md): counterpart of Android's jni_android.c + DmActivity.java.
//   Main thread: SDL window and events (controllers, keyboard, touch, window size); host thread: Vulkan initialization, then dm_main (the guest runs on it, as on Android).
//   Directories (DM_HOME, by default found in the order below):
//     <DM_HOME>/dm/      the import pack (linux/dm made by vortex_android.py --target linux: out/ shaders/ overlay/ overlay_variants/ derived.tsv pack_info.txt), optional env
//     <DM_HOME>/data/    game resources (the Switch release's RomFS/data copied whole: the .data archives and .build.config); DM_GAME_DATA may point elsewhere
//     <DM_HOME>/romfs/   links made by the host (romfs/data/* -> data/*), save/ and temp/ for saves and temporary files, boot.log for the log
//   DM_HOME default: DM_HOME from ~/.config/vortex-inferno/ubicacion; a "VorteX Inferno" folder next to the AppImage (portable); ~/Games/VorteX-Inferno/VorteX Inferno; else
//   $XDG_DATA_HOME/vortex-inferno. The older names (D2R Vortex / D2R Mobile, ~/Games/D2R, d2r-mobile) are still found, see pick_home.
#include "../host/dm.h"
#include "../host/dm_input.h"
#include "../host/dm_vortex_version.h"
#include "../host/front.h"
#include "../host/hle.h"
#include "../android/overlay_validate.h"
#include "dm_overlay_contract.h"
#include "vulkan_present_linux.h"
#include <SDL2/SDL.h>
#include <SDL2/SDL_vulkan.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdatomic.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

#ifndef DM_PRODUCT_CODE
#error "DM_PRODUCT_CODE（dm/PRODUCT）由 CMake 传入 | DM_PRODUCT_CODE (dm/PRODUCT) comes from CMake"
#endif

void front_android_set_window(void *win, int w, int h);
void front_android_set_refresh(float hz);
uint64_t front_game_res(int docked);
int dm_main(int argc, char **argv);
void dm_padmode_request_glyph(int glyph);
int dm_custom_get(const char *key); void dm_custom_init(const char *dir);
void dm_host_shutdown(const char *why);
int dm_derived_reload(void) __attribute__((weak));

static char g_home[1024], g_runtime[1100], g_src[1100];
static FILE *g_logf;
static int g_err_fd = -1;
static Uint32 g_ev_failed;            // SDL 用户事件：宿主线程启动失败 | SDL user event: the host thread failed to start
static Uint32 g_ev_rumble;            // SDL user event: the game changed the vibration (hle_hid.c, dm_rumble_notify)
static _Atomic int g_rumble_queued;
extern void (*dm_rumble_notify)(void); uint32_t dm_rumble_poll(uint16_t *strong, uint16_t *weak);
static void rumble_notify(void) { if (!atomic_exchange(&g_rumble_queued, 1)) { SDL_Event ev = {0}; ev.type = g_ev_rumble; SDL_PushEvent(&ev); } }
// Vibración: se aplica a todos los mandos abiertos. El juego deja un valor hasta cambiarlo; SDL corta al pasar la duración, así que mientras dure
// se renueva en cada vuelta del bucle (como mucho cada 250 ms) con 600 ms de margen. | Vibration on every open pad; renewed while active.
static uint16_t g_rb_strong, g_rb_weak;
static void rumble_apply(int force);
static SDL_Window *g_window;

// ---- 日志：stderr → 管道 → 本线程，逐行写 boot.log 并照原样写回终端 | Log: stderr -> pipe -> this thread, each line to boot.log and back to the terminal ----
static void *log_pump(void *arg) {
    int fd = (int)(intptr_t)arg; char buf[4096]; ssize_t k;
    while ((k = read(fd, buf, sizeof buf)) > 0) {
        if (g_err_fd >= 0) { ssize_t off = 0; while (off < k) { ssize_t w = write(g_err_fd, buf + off, (size_t)(k - off)); if (w <= 0) break; off += w; } }
        if (g_logf) { fwrite(buf, 1, (size_t)k, g_logf); fflush(g_logf); }
    }
    return NULL;
}
static void log_init(void) {
    char p[1200]; snprintf(p, sizeof p, "%s/boot.log", g_home);
    g_logf = fopen(p, "w");
    int fds[2]; if (pipe(fds)) return;
    g_err_fd = dup(2); dup2(fds[1], 2); close(fds[1]); setvbuf(stderr, NULL, _IOLBF, 0);
    pthread_t th; if (!pthread_create(&th, NULL, log_pump, (void *)(intptr_t)fds[0])) pthread_detach(th);
}

static void mkdirs(const char *p) {
    char b[1200]; snprintf(b, sizeof b, "%s", p);
    for (char *s = b + 1; *s; s++) if (*s == '/') { *s = 0; mkdir(b, 0755); *s = '/'; }
    mkdir(b, 0755);
}
static int is_dir(const char *p) { struct stat st; return !stat(p, &st) && S_ISDIR(st.st_mode); }

// DM_HOME：环境变量 > ubicacion > AppImage 旁的「VorteX Inferno」> ~/Games/VorteX-Inferno > $XDG_DATA_HOME/vortex-inferno
// DM_HOME: environment > ubicacion > "VorteX Inferno" next to the AppImage > ~/Games/VorteX-Inferno > $XDG_DATA_HOME/vortex-inferno
// Los nombres viejos (D2R Vortex, D2R Mobile, ~/Games/D2R, ~/.config/d2r-mobile, d2r-mobile) se aceptan detrás de los nuevos: AppRun ejecuta
// antes migrar_nombre.sh, que los renombra, pero si no pudo (otra unidad, permisos) el juego sigue encontrando la instalación vieja.
// Old names are accepted after the new ones: AppRun runs migrar_nombre.sh first, but if it could not rename, the old install is still found.
static const char *const k_dirnames[] = { DM_VORTEX_NAME, "D2R Vortex", "D2R Mobile" };   // carpeta de juego: actual primero | game folder: current first
static int cfg_dm_home(const char *h, const char *sub) {
    char p[1100], line[1200]; snprintf(p, sizeof p, "%s/.config/%s/ubicacion", h, sub); FILE *f = fopen(p, "r"); if (!f) return 0;
    while (fgets(line, sizeof line, f)) { line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, "DM_HOME=", 8)) { char c[1300]; snprintf(c, sizeof c, "%s/dm", line + 8);
            if (is_dir(c)) { snprintf(g_home, sizeof g_home, "%s", line + 8); fclose(f); return 1; } } }
    fclose(f); return 0;
}
static void pick_home(void) {
    const char *e = getenv("DM_HOME");
    if (e && *e) { snprintf(g_home, sizeof g_home, "%s", e); return; }
    const char *x = getenv("XDG_DATA_HOME"), *h = getenv("HOME");
    // dónde lo instaló run.sh (puede ser la SD): ~/.config/vortex-inferno/ubicacion (o la de d2r-mobile), línea DM_HOME= | where run.sh installed it
    if (h && *h && (cfg_dm_home(h, "vortex-inferno") || cfg_dm_home(h, "d2r-mobile"))) return;
    const char *ai = getenv("APPIMAGE");
    if (ai && *ai) {   // carpeta «VorteX Inferno» junto a la AppImage (instalación portátil) | a "VorteX Inferno" folder next to the AppImage (portable)
        char d[1024]; snprintf(d, sizeof d, "%s", ai); char *sl = strrchr(d, '/');
        if (sl) { *sl = 0;
            for (int i = 0; i < 3; i++) { char c[1100]; snprintf(c, sizeof c, "%s/%s", d, k_dirnames[i]); if (is_dir(c)) { snprintf(g_home, sizeof g_home, "%s", c); return; } } }
    }
    if (h && *h) {   // lo que instala run.sh por defecto (y el de versiones anteriores) | run.sh's default install (and older versions')
        static const char *const top[] = { "Games/VorteX-Inferno", "Games/D2R" };
        for (int t = 0; t < 2; t++) for (int i = 0; i < 3; i++) { char c[1100]; snprintf(c, sizeof c, "%s/%s/%s/dm", h, top[t], k_dirnames[i]);
            if (is_dir(c)) { snprintf(g_home, sizeof g_home, "%s/%s/%s", h, top[t], k_dirnames[i]); return; } }
    }
    char old[1100]; if (x && *x) snprintf(old, sizeof old, "%s/d2r-mobile", x); else snprintf(old, sizeof old, "%s/.local/share/d2r-mobile", h && *h ? h : "/tmp");
    if (x && *x) snprintf(g_home, sizeof g_home, "%s/vortex-inferno", x);
    else snprintf(g_home, sizeof g_home, "%s/.local/share/vortex-inferno", h && *h ? h : "/tmp");
    if (!is_dir(g_home) && is_dir(old)) snprintf(g_home, sizeof g_home, "%s", old);   // de versiones anteriores | from older versions
}

// 测试用：<runtime>/env 每行 KEY=VALUE（# 开头为注释），在下面的缺省值之前设进环境（同安卓 files/dm/env）
// For testing: each KEY=VALUE line of <runtime>/env (# starts a comment) is set before the defaults below (as Android's files/dm/env)
static void load_env_file(const char *dir) {
    char path[1300]; snprintf(path, sizeof path, "%s/env", dir);
    FILE *fp = fopen(path, "r"); if (!fp) return;
    char line[512];
    while (fgets(line, sizeof line, fp)) {
        line[strcspn(line, "\r\n")] = 0;
        char *eq = strchr(line, '=');
        if (!line[0] || line[0] == '#' || !eq || eq == line) continue;
        *eq = 0; setenv(line, eq + 1, 1); LOG("boot: 环境 %s=%s（来自 %s）", line, eq + 1, path);
    }
    fclose(fp);
}

// romfs/data/ 下逐个链接到资源目录的文件（同安卓 link_romfs：.data、.data.holes、.build.config；电脑上常被存成无点名 build.config）
// Link each file of the resource dir under romfs/data/ (as Android's link_romfs: .data, .data.holes, .build.config; often saved as build.config on a computer)
static int link_romfs(const char *romfs) {
    char data[1200]; snprintf(data, sizeof data, "%s/data", romfs); mkdirs(data);
    DIR *d = opendir(g_src); if (!d) { LOG("【红】资源目录打不开 %s：errno %d", g_src, errno); return -1; }
    struct dirent *e; int n = 0;
    while ((e = readdir(d))) {
        const char *nm = e->d_name; size_t l = strlen(nm);
        if (!(l > 5 && !strcmp(nm + l - 5, ".data")) && !(l > 11 && !strcmp(nm + l - 11, ".data.holes")) && strcmp(nm, ".build.config") && strcmp(nm, "build.config")
            && strcmp(nm, "build_manifest.psv")) continue;   // el manifiesto: hle_fs.c mira en él si hay voces en español | the manifest: hle_fs.c checks it for Spanish voices
        char from[1400], to[1400]; snprintf(from, sizeof from, "%s/%s", g_src, nm);
        snprintf(to, sizeof to, "%s/%s", data, strcmp(nm, "build.config") ? nm : ".build.config");
        unlink(to); if (!symlink(from, to)) n++;
    }
    closedir(d);
    return n;
}

// 覆盖层变体（同 jni_android.c overlay_variant；说明见那里）| Overlay variants (as jni_android.c overlay_variant; see the comments there)
static int overlay_variant(const char *overlay, char *out, size_t n) {
    char vdir[1300]; snprintf(vdir, sizeof vdir, "%s_variants", overlay);
    DIR *d = opendir(vdir); if (!d) return 0;
    char names[16][64]; int nv = 0; struct dirent *e;
    while ((e = readdir(d)) && nv < 16) if (e->d_name[0] != '.' && strlen(e->d_name) < sizeof names[0]) strlcpy(names[nv++], e->d_name, sizeof names[0]);
    closedir(d);
    const char *sv = getenv("DM_SAVE"); char sd[1100]; strlcpy(sd, sv ? sv : g_home, sizeof sd);
    char *sl = strrchr(sd, '/'); if (sl) *sl = 0;
    dm_custom_init(sd);
    char keys[16][64]; int nk = 0, on = 0;
    for (int i = 0; i < nv; i++) { char t[64], *sp = NULL; strlcpy(t, names[i], sizeof t);
        for (char *k = strtok_r(t, "+", &sp); k; k = strtok_r(NULL, "+", &sp)) {
            int seen = 0; for (int j = 0; j < nk; j++) seen |= !strcmp(keys[j], k);
            if (!seen && nk < 16) { strlcpy(keys[nk++], k, sizeof keys[0]); on += dm_custom_get(k) != 0; } } }
    if (!on) { LOG("boot: 覆盖层变体 %d 份，开关都关着，用 overlay", nv); return 0; }
    for (int i = 0; i < nv; i++) { char t[64], *sp = NULL; int cnt = 0, all = 1; strlcpy(t, names[i], sizeof t);
        for (char *k = strtok_r(t, "+", &sp); k; k = strtok_r(NULL, "+", &sp)) { cnt++; all &= dm_custom_get(k) != 0; }
        if (!all || cnt != on) continue;
        char path[1400], reason[256]; snprintf(path, sizeof path, "%s/%s", vdir, names[i]);
        dm_overlay_result r = dm_overlay_validate(path, DM_OVERLAY_SOURCE_SHA256, reason, sizeof reason);
        if (r != DM_OVERLAY_OK) { LOG("boot: 【红】覆盖层变体 %s 不能用（%d：%s），按开关全关启动", names[i], r, reason); return 0; }
        if (snprintf(out, n, "%s:%s", path, overlay) >= (int)n) return 0;
        LOG("boot: 覆盖层变体 %s（开关开着，叠在 overlay 前面）", names[i]); return 1; }
    LOG("boot: 【红】开着的 %d 个覆盖层开关没有对应的变体，按开关全关启动", on);
    return 0;
}

// 导入包必须来自同一版本（产物代号相同、目标是 linux）| The import pack must come from the same release (same product code, target linux)
static int check_pack_info(char *why, size_t n) {
    char p[1300]; snprintf(p, sizeof p, "%s/pack_info.txt", g_runtime);
    FILE *f = fopen(p, "r"); if (!f) { snprintf(why, n, "falta / missing %s", p); return -1; }
    char line[256], prod[128] = "", tgt[64] = "";
    while (fgets(line, sizeof line, f)) { line[strcspn(line, "\r\n")] = 0;
        if (!strncmp(line, "PRODUCT=", 8)) strlcpy(prod, line + 8, sizeof prod);
        if (!strncmp(line, "TARGET=", 7)) strlcpy(tgt, line + 7, sizeof tgt); }
    fclose(f);
    if (strcmp(tgt, "linux")) { snprintf(why, n, "pack_info TARGET=%s (se necesita / needs linux: vortex_android.py --target linux)", tgt); return -1; }
    if (strcmp(prod, DM_PRODUCT_CODE)) { snprintf(why, n, "pack_info PRODUCT=%s, esta AppImage / this AppImage = %s", prod, DM_PRODUCT_CODE); return -1; }
    return 0;
}

// 启动前的准备与检查（同安卓 nativeStart）；返回 0 = 可以起宿主线程，否则 why 里是给玩家看的原因
// Preparation and checks before starting (as Android's nativeStart); 0 = ready to start the host thread, otherwise why holds the reason shown to the player
static int prepare(char *why, size_t wn) {
    snprintf(g_runtime, sizeof g_runtime, "%s/dm", g_home);
    load_env_file(g_runtime);   // 先读：env 里可以写 DM_GAME_DATA（资源放在 SD 卡等别处时）| read first: env may set DM_GAME_DATA (resources elsewhere, e.g. on the SD card)
    const char *gd = getenv("DM_GAME_DATA");
    if (gd && *gd) snprintf(g_src, sizeof g_src, "%s", gd); else snprintf(g_src, sizeof g_src, "%s/data", g_home);
    static const char port_tag[] = "D2RARM-PORT-VERSION=" DM_LINUX_PORT_VERSION;   // run.sh lo busca en la AppImage | run.sh looks for it in the AppImage
    LOG("boot: VorteX Inferno Linux %s (%s)，目录 %s，导入包 %s，资源 %s", DM_PRODUCT_CODE, port_tag, g_home, g_runtime, g_src);
    char romfs[1200], save[1200], temp[1200], p[1400];
    snprintf(romfs, sizeof romfs, "%s/romfs", g_home); snprintf(save, sizeof save, "%s/save", g_home); snprintf(temp, sizeof temp, "%s/temp", g_home);
    mkdirs(save); mkdirs(temp);
    setenv("DM_ROMFS", romfs, 0); setenv("DM_SAVE", save, 0); setenv("DM_TEMP", temp, 0);
    snprintf(p, sizeof p, "%s/derived.tsv", g_runtime); setenv("DM_DERIVED", p, 0);
    // 缺省值同安卓（jni_android.c 逐条写了理由与实测）；env 文件或启动环境里设过的不覆盖
    // Defaults as on Android (jni_android.c gives the reason and the measurements for each); values already set by the env file or the launch environment win
    static const char *const defaults[][2] = {
        {"DM_GFX_WB_SKIP", "1"}, {"DM_GFX_PIPE_MEMO", "1"}, {"DM_3D_SCALE_DEFAULT", "0.85"}, {"DM_NVN_SYNC", "1"},
        {"DM_GFX_NATIVE_BC", "1"}, {"DM_GFX_QUAD_DERIVATIVES", "1"}, {"DM_GFX_WARP32", "1"}, {"DM_GFX_LDC_FOLD", "1"},
        {"DM_GFX_FORWARD_TEMPS", "1"}, {"DM_GFX_NAN_MINMAX", "1"}, {"DM_GFX_DEFER_EVENTS", "2"}, {"DM_GFX_READ_PREFLIGHT", "0"},
        {"DM_GFX_XVIEW_GUARD", "1"}, {"DM_GFX_UPLOAD_PROLOGUE", "1"}, {"DM_GFX_SHADER_REUSE", "1"}, {"DM_GFX_VCACHE", "1"},
        {"DM_GFX_TEX_DIRTY", "1"}, {"DM_GFX_ASYNC_POOL_RESET", "1"}, {"DM_GFX_PERF_SAMPLE", "0"}, {"DM_HLE_SPIN_US", "30"},
        // Como el original en Android desde dic 2026: los dibujos de mezcla/partículas compilan los pipelines nuevos en segundo plano (sin tirones de 18-50 ms la primera vez)
        // As upstream on Android since Dec 2026: blended/particle draws compile new pipelines in the background (no 18-50 ms first-seen hitches)
        {"DM_GFX_ASYNC_PIPELINES", "1"},
    };
    for (unsigned i = 0; i < sizeof defaults / sizeof defaults[0]; i++) setenv(defaults[i][0], defaults[i][1], 0);
    // 开机就用手柄版布局（dm_padmode.c 在游戏建面板前定布局，front_run 的切换请求来得太晚会被盖掉）；DM_LINUX_TOUCH=1 留在触屏版
    // Boot straight into the controller layout (dm_padmode.c picks the layout before the game builds panels; the front_run request comes too late and is overwritten); DM_LINUX_TOUCH=1 keeps touch
    { const char *t = getenv("DM_LINUX_TOUCH"); if (!(t && *t == '1')) setenv("DM_PAD_BOOT", "1", 0); }
    if (!getenv("DM_LANG")) {   // 首次的语言按系统（LANG=es_ES.UTF-8 → es）| first-run language from the system (LANG=es_ES.UTF-8 -> es)
        const char *l = getenv("LC_ALL"); if (!l || !*l) l = getenv("LANG");
        if (l && *l && strcmp(l, "C") && strcmp(l, "POSIX")) { char lg[16]; size_t k = strcspn(l, "_.@"); if (k >= sizeof lg) k = sizeof lg - 1; memcpy(lg, l, k); lg[k] = 0; setenv("DM_LANG", lg, 0); }
    }
    // Idioma del juego elegido en el launcher (DM_GAME_LANG = índice del juego): también vale para la primera instalación (DM_LANG) y se escribe
    // en Settings.json antes de arrancar, texto y voces a la vez | Game language from the launcher: also used for a first install (DM_LANG) and
    // written into Settings.json before boot, text and voices together
    { const char *gl = getenv("DM_GAME_LANG");
      if (gl && *gl) { int g = atoi(gl); const char *tag = g == 0 ? "en" : g == 2 ? "es-ES" : g == 10 ? "es-MX" : g == 12 ? "pt" : g == 7 ? "ru" : g == 5 ? "ko" : g == 8 ? "zh" : NULL;
                       if (tag) setenv("DM_LANG", tag, 1); LOG("boot: idioma del juego %d (%s)", g, tag ? tag : "?"); } }
    if (chdir(g_home)) LOG("【红】chdir %s 失败 errno %d", g_home, errno);
    if (!is_dir(g_runtime)) { snprintf(why, wn, "No está el paquete de importación / Import pack missing:\n%s\n\nCópialo ahí (linux/dm de vortex_android.py --target linux).\nCopy it there (linux/dm from vortex_android.py --target linux).", g_runtime); return -3; }
    if (check_pack_info(why, wn)) return -11;
    int n = link_romfs(romfs);
    LOG("boot: 资源链接 %d 个文件", n);
    { void dm_linux_lang_preapply(const char *save_dir); dm_linux_lang_preapply(getenv("DM_SAVE")); }   // tras enlazar la RomFS: mira si hay voces | after linking the RomFS: checks for voices
    if (n <= 0) { snprintf(why, wn, "No hay archivos del juego / No game data in:\n%s\n\nCopia ahí RomFS/data (los .data y .build.config).\nCopy RomFS/data there (the .data files and .build.config).", g_src); return -2; }
    const char *modules[] = {"main.patched.bin", "main.fixups.tsv", "main.gates.tsv", "sdk.patched.bin", "sdk.fixups.tsv", "sdk.gates.tsv"};
    for (unsigned i = 0; i < sizeof modules / sizeof modules[0]; i++) {
        snprintf(p, sizeof p, "%s/out/%s", g_runtime, modules[i]);
        if (access(p, R_OK)) { snprintf(why, wn, "Falta / Missing %s", p); return -3; }
    }
    snprintf(p, sizeof p, "%s/data/.build.config", romfs);
    if (access(p, R_OK)) { snprintf(why, wn, "Falta .build.config en / Missing .build.config in %s", g_src); return -5; }
    snprintf(p, sizeof p, "%s/shaders", g_runtime);
    DIR *sd = opendir(p); int have_shader = 0;
    if (sd) { struct dirent *e; while ((e = readdir(sd))) { size_t l = strlen(e->d_name); if (l > 4 && !strcmp(e->d_name + l - 4, ".xgs")) { have_shader = 1; break; } } closedir(sd); }
    if (!have_shader) { snprintf(why, wn, "No hay shaders (.xgs) en / No shader bundles in %s", p); return -4; }
    snprintf(p, sizeof p, "%s/overlay", g_runtime);
    char reason[256];
    dm_overlay_result ov = dm_overlay_validate(p, DM_OVERLAY_SOURCE_SHA256, reason, sizeof reason);
    if (ov != DM_OVERLAY_OK) { LOG("boot: overlay rejected (%d): %s", ov, reason); snprintf(why, wn, "Overlay no válido / Overlay rejected (%d): %s\n\nRegenera el paquete con esta versión. / Rebuild the pack with this release.", ov, reason); return ov == DM_OVERLAY_MISSING ? -9 : -10; }
    LOG("boot: overlay verified source=%s", DM_OVERLAY_SOURCE_SHA256);
    char layered[2800];
    setenv("DM_ROMFS_OVERLAY", overlay_variant(p, layered, sizeof layered) ? layered : p, 1);
    if (dm_derived_reload && dm_derived_reload()) { snprintf(why, wn, "derived.tsv incompleto / incomplete (%s)", getenv("DM_DERIVED")); return -12; }
    return 0;
}

static void boot_failed(int code, const char *msg) {
    LOG("boot: 失败 %d：%s", code, msg);
    SDL_Event ev = {0}; ev.type = g_ev_failed; ev.user.code = code; ev.user.data1 = strdup(msg ? msg : ""); SDL_PushEvent(&ev);
}
static void *host_thread(void *arg) {
    (void)arg;
    char out[1200], shaders[1200], error[512] = {0};
    snprintf(out, sizeof out, "%s/out", g_runtime); snprintf(shaders, sizeof shaders, "%s/shaders", g_runtime);
    int rc = dm_linux_vk_initialize(shaders, error, sizeof error);
    if (rc) { char m[700]; snprintf(m, sizeof m, "Vulkan no se pudo iniciar / Vulkan initialization failed (%d):\n%s", rc, error); boot_failed(-6, m); return NULL; }
    char *argv[] = {"dmhost", out, "main", "sdk", NULL};
    LOG("boot: dm_main %s", out);
    rc = dm_main(4, argv);
    LOG("boot: dm_main 返回 %d", rc);
    boot_failed(-7, "El juego terminó / The game exited");
    return NULL;
}

// ---- 文本输入（软键盘 swkbd：角色名等）| Text input (software keyboard swkbd: character names etc.) ----
// 先试 kdialog（KDE / ArmadaOS 桌面）再试 zenity；都没有或取消前没能弹出（gamescope 游戏模式下常见）时：有初始文字就用它，否则用 DM_LINUX_NAME 或「Nephalem」。
// Try kdialog (KDE / the ArmadaOS desktop), then zenity; when neither exists or none could be shown (common in gamescope game mode): use the initial
// text when there is one, else DM_LINUX_NAME or "Nephalem".
static int run_dialog(char *const argv[], char *out, int cap) {
    int fds[2]; if (pipe(fds)) return -1;
    pid_t pid = fork();
    if (pid < 0) { close(fds[0]); close(fds[1]); return -1; }
    if (!pid) { dup2(fds[1], 1); close(fds[0]); close(fds[1]); int nul = open("/dev/null", O_WRONLY); if (nul >= 0) dup2(nul, 2); execvp(argv[0], argv); _exit(127); }
    close(fds[1]); int len = 0; ssize_t k;
    while (len < cap - 1 && (k = read(fds[0], out + len, (size_t)(cap - 1 - len))) > 0) len += (int)k;
    close(fds[0]); out[len] = 0; out[strcspn(out, "\r\n")] = 0;
    int st = 0; waitpid(pid, &st, 0);
    if (!WIFEXITED(st)) return -1;
    int c = WEXITSTATUS(st); return c == 0 ? 1 : c == 127 ? -1 : 0;   // 1 确定，0 取消，-1 没有这个工具 | 1 confirmed, 0 cancelled, -1 no such tool
}
int front_linux_text_input(const char *title, const char *sub, const char *guide, const char *initial, int max_chars, char *out, int out_cap) {
    (void)max_chars;
    char text[1024]; snprintf(text, sizeof text, "%s%s%s", sub ? sub : "", sub && *sub && guide && *guide ? "\n" : "", guide ? guide : "");
    const char *t = title && *title ? title : "VorteX Inferno", *init = initial ? initial : "";
    if (!getenv("DM_LINUX_NO_DIALOG")) {
        char *kd[] = {"kdialog", "--title", (char *)t, "--inputbox", text, (char *)init, NULL};
        char et[1100]; snprintf(et, sizeof et, "--entry-text=%s", init); char tt[1100]; snprintf(tt, sizeof tt, "--text=%s", *text ? text : t); char ti[300]; snprintf(ti, sizeof ti, "--title=%s", t);
        char *zn[] = {"zenity", "--entry", ti, tt, et, NULL};
        int r = run_dialog(kd, out, out_cap);
        if (r < 0) r = run_dialog(zn, out, out_cap);
        if (r == 1 && *out) { LOG("文本输入：%s → 「%s」", r == 1 ? "确定" : "取消", out); return 1; }
        if (r == 0) { LOG("文本输入：取消"); return 0; }
    }
    const char *e = getenv("DM_LINUX_NAME");
    strlcpy(out, *init ? init : e && *e ? e : "Nephalem", (size_t)out_cap);
    LOG("文本输入：没有可用的输入框，用「%s」", out);
    return 1;
}

// ---- 手柄 / 键盘 → 宿主手柄状态（按键位同安卓 PadInput.java：按标签对应，A = 标着 A 的键）----
// ---- Controllers / keyboard -> host controller state (bits as Android's PadInput.java: by label, A = the button labelled A) ----
#define MAXPAD 8
static SDL_GameController *g_pads[MAXPAD];
static uint64_t g_kbd_buttons; static int g_kbd_lx, g_kbd_ly, g_kbd_rx, g_kbd_ry;
static int g_glyph = -1;
static int clamp16(int v) { return v > DM_STICK_MAX ? DM_STICK_MAX : v < -DM_STICK_MAX ? -DM_STICK_MAX : v; }
// 圆形死区：Linux 的 evdev 给的是摇杆原始值，静止时的抖动会让角色自己走（安卓由系统先滤掉）。缺省 15%，DM_PAD_DEADZONE=<百分比> 可改；
// 死区外按比例拉回满量程，推到底仍是满值。
// Radial deadzone: Linux evdev hands over raw stick values, and the jitter of a resting stick makes the character walk on its own (Android's
// system filters it first). Default 15%, DM_PAD_DEADZONE=<percent> changes it; outside the zone the range is rescaled so a full push is still full.
static void deadzone(int *x, int *y) {
    static int dz = -1;
    if (dz < 0) { const char *e = getenv("DM_PAD_DEADZONE"); int p = e && *e ? atoi(e) : 15; if (p < 0) p = 0; if (p > 90) p = 90; dz = DM_STICK_MAX * p / 100; }
    double m = sqrt((double)*x * *x + (double)*y * *y);
    if (m <= dz) { *x = *y = 0; return; }
    double out = (m - dz) / (DM_STICK_MAX - dz) * DM_STICK_MAX; if (out > DM_STICK_MAX) out = DM_STICK_MAX;
    *x = (int)lround(*x / m * out); *y = (int)lround(*y / m * out);
}
static int glyph_of(SDL_GameController *c) {
    const char *e = getenv("DM_PAD_GLYPH");   // switch / xbox / ps：覆盖自动判断 | switch / xbox / ps: override the detection
    if (e && *e) return !strcmp(e, "ps") ? DM_GLYPH_PS : !strcmp(e, "switch") ? DM_GLYPH_PAD : DM_GLYPH_XBOX;
#if SDL_VERSION_ATLEAST(2, 0, 12)
    switch (SDL_GameControllerGetType(c)) {
    case SDL_CONTROLLER_TYPE_PS3: case SDL_CONTROLLER_TYPE_PS4:
#if SDL_VERSION_ATLEAST(2, 0, 14)
    case SDL_CONTROLLER_TYPE_PS5:
#endif
        return DM_GLYPH_PS;
    case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO: return DM_GLYPH_PAD;
    default: return DM_GLYPH_XBOX;   // 掌机内置手柄几乎都是 Xbox 布局 | built-in handheld controllers are nearly all Xbox layout
    }
#else
    (void)c; return DM_GLYPH_XBOX;
#endif
}
// 面键按位置对上屏幕上的键帽（同 dm_padmap.h 的 Xbox 键位）：SDL 的 A/B/X/Y 是 Xbox 位置（下 A、右 B、左 X、上 Y），游戏的 X 在 Switch 上是上方键。
//   Xbox 与 Switch 键帽都按位置画（游戏 X = 上方键的图），所以上下左右要对上：上方键 → 游戏 X、左方键 → 游戏 Y。PS 键帽把游戏 X 画成左方的 □，不换。
//   任天堂手柄 SDL 按键帽字母给（右 A、下 B、上 X、左 Y），与 Switch 一致不换；配 Xbox 键帽时换 A/B（同 dm_padmap_face_xbox）。
// Face buttons match the on-screen glyphs by position (as the Xbox layout of dm_padmap.h): SDL's A/B/X/Y are Xbox positions (bottom A, right B, left X,
//   top Y) and the game's X is the top button on a Switch. Xbox and Switch glyphs are both drawn by position (game X = the top button's picture), so the top
//   button must be game X and the left one game Y. PS glyphs draw game X as the left □, so no swap. Nintendo controllers are reported by their printed letters
//   (right A, bottom B, top X, left Y), same as the Switch, so no swap; with Xbox glyphs A/B swap (as dm_padmap_face_xbox).
static int pad_nintendo(SDL_GameController *c) {
#if SDL_VERSION_ATLEAST(2, 0, 12)
    if (SDL_GameControllerGetType(c) == SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_PRO) return 1;
#endif
#if SDL_VERSION_ATLEAST(2, 24, 0)
    switch ((int)SDL_GameControllerGetType(c)) { case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_LEFT: case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_RIGHT:
    case SDL_CONTROLLER_TYPE_NINTENDO_SWITCH_JOYCON_PAIR: return 1; default: break; }
#endif
    (void)c; return 0;
}
static uint64_t pad_face(SDL_GameController *c) {
    int a = SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_A), b = SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_B);
    int x = SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_X), y = SDL_GameControllerGetButton(c, SDL_CONTROLLER_BUTTON_Y);
    int g = glyph_of(c), t;
    if (pad_nintendo(c)) { if (g == DM_GLYPH_XBOX) { t = a; a = b; b = t; } }
    else if (g != DM_GLYPH_PS) { t = x; x = y; y = t; }
    return (a ? DM_BTN_A : 0) | (b ? DM_BTN_B : 0) | (x ? DM_BTN_X : 0) | (y ? DM_BTN_Y : 0);
}
// 每次都发（开机时 dm_padmode_boot 会把键帽重置成 Switch 款，只在变化时发会漏掉）；日志只在变化时记
// Sent every time (dm_padmode_boot resets the glyphs to Switch at boot, so sending only on change would miss it); logged only on change
static void set_glyph(int g) { if (g != g_glyph) { g_glyph = g; LOG("键帽：%d", g); } dm_padmode_request_glyph(g); }
static void pad_publish(void) {
    static const struct { SDL_GameControllerButton b; uint64_t bit; } map[] = {
        {SDL_CONTROLLER_BUTTON_LEFTSTICK, DM_BTN_LS}, {SDL_CONTROLLER_BUTTON_RIGHTSTICK, DM_BTN_RS},
        {SDL_CONTROLLER_BUTTON_LEFTSHOULDER, DM_BTN_L}, {SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, DM_BTN_R},
        {SDL_CONTROLLER_BUTTON_START, DM_BTN_PLUS}, {SDL_CONTROLLER_BUTTON_BACK, DM_BTN_MINUS}, {SDL_CONTROLLER_BUTTON_GUIDE, DM_BTN_MINUS},
        {SDL_CONTROLLER_BUTTON_DPAD_LEFT, DM_BTN_LEFT}, {SDL_CONTROLLER_BUTTON_DPAD_UP, DM_BTN_UP},
        {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, DM_BTN_RIGHT}, {SDL_CONTROLLER_BUTTON_DPAD_DOWN, DM_BTN_DOWN},
    };
    uint64_t bits = g_kbd_buttons; int lx = g_kbd_lx, ly = g_kbd_ly, rx = g_kbd_rx, ry = g_kbd_ry;
    for (int i = 0; i < MAXPAD; i++) {
        SDL_GameController *c = g_pads[i]; if (!c) continue;
        for (unsigned k = 0; k < sizeof map / sizeof map[0]; k++) if (SDL_GameControllerGetButton(c, map[k].b)) bits |= map[k].bit;
        bits |= pad_face(c);   // A/B/X/Y por posición | A/B/X/Y by position
        if (SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERLEFT) > 9830) bits |= DM_BTN_ZL;    // 30%
        if (SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 9830) bits |= DM_BTN_ZR;
        // 每根摇杆取推得最远的（同安卓）；SDL 向下为正，宿主向上为正 | each stick takes the one pushed furthest (as Android); SDL is down-positive, the host up-positive
        int ax = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX), ay = -SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY);
        int bx = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_RIGHTX), by = -SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_RIGHTY);
        if ((long)ax * ax + (long)ay * ay > (long)lx * lx + (long)ly * ly) { lx = ax; ly = ay; }
        if ((long)bx * bx + (long)by * by > (long)rx * rx + (long)ry * ry) { rx = bx; ry = by; }
    }
    deadzone(&lx, &ly); deadzone(&rx, &ry);
    static uint64_t prev; static int logged;
    if (bits && !prev && logged < 30) { LOG("手柄：按下 buttons=%#llx lx=%d ly=%d rx=%d ry=%d", (unsigned long long)bits, lx, ly, rx, ry); ++logged; }
    prev = bits;
    dm_pad_set(bits, clamp16(lx), clamp16(ly), clamp16(rx), clamp16(ry));
}
static void pad_open(int index) {
    if (!SDL_IsGameController(index)) return;
    SDL_GameController *c = SDL_GameControllerOpen(index); if (!c) return;
    SDL_JoystickID id = SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(c));
    for (int i = 0; i < MAXPAD; i++) if (g_pads[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(g_pads[i])) == id) { SDL_GameControllerClose(c); return; }
    for (int i = 0; i < MAXPAD; i++) if (!g_pads[i]) { g_pads[i] = c; LOG("手柄接上：%s", SDL_GameControllerName(c)); set_glyph(glyph_of(c)); return; }
    SDL_GameControllerClose(c);
}
static void rumble_apply(int force) {
    static Uint32 last; Uint32 now = SDL_GetTicks();
    if (!force && !(g_rb_strong | g_rb_weak)) return;
    if (!force && now - last < 200) return;
    last = now;
    for (int i = 0; i < MAXPAD; i++) if (g_pads[i]) SDL_GameControllerRumble(g_pads[i], g_rb_strong, g_rb_weak, (g_rb_strong | g_rb_weak) ? 600 : 0);
}
static void pad_close(SDL_JoystickID id) {
    for (int i = 0; i < MAXPAD; i++) if (g_pads[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(g_pads[i])) == id) { LOG("手柄断开：%s", SDL_GameControllerName(g_pads[i])); SDL_GameControllerClose(g_pads[i]); g_pads[i] = NULL; }
    pad_publish();
}
// 键盘（桌面模式 / 测试）：方向键 = 十字键，WASD = 左摇杆，IJKL = 右摇杆，Enter/Space = A，Esc/Backspace = B，E = X，Q = Y，1/3 = L/R，Z/C = ZL/ZR，P = +，Tab = −
// Keyboard (desktop mode / testing): arrows = d-pad, WASD = left stick, IJKL = right stick, Enter/Space = A, Esc/Backspace = B, E = X, Q = Y, 1/3 = L/R, Z/C = ZL/ZR, P = +, Tab = -
static void key(SDL_Keycode k, int down) {
    uint64_t bit = 0;
    switch (k) {
    case SDLK_RETURN: case SDLK_SPACE: case SDLK_KP_ENTER: bit = DM_BTN_A; break;
    case SDLK_ESCAPE: case SDLK_BACKSPACE: bit = DM_BTN_B; break;
    case SDLK_e: bit = DM_BTN_X; break;  case SDLK_q: bit = DM_BTN_Y; break;
    case SDLK_1: bit = DM_BTN_L; break;  case SDLK_3: bit = DM_BTN_R; break;
    case SDLK_z: bit = DM_BTN_ZL; break; case SDLK_c: bit = DM_BTN_ZR; break;
    case SDLK_p: bit = DM_BTN_PLUS; break; case SDLK_TAB: bit = DM_BTN_MINUS; break;
    case SDLK_LEFT: bit = DM_BTN_LEFT; break; case SDLK_RIGHT: bit = DM_BTN_RIGHT; break;
    case SDLK_UP: bit = DM_BTN_UP; break; case SDLK_DOWN: bit = DM_BTN_DOWN; break;
    }
    if (bit) { if (down) g_kbd_buttons |= bit; else g_kbd_buttons &= ~bit; }
    const Uint8 *ks = SDL_GetKeyboardState(NULL);
    g_kbd_lx = (ks[SDL_SCANCODE_D] - ks[SDL_SCANCODE_A]) * DM_STICK_MAX; g_kbd_ly = (ks[SDL_SCANCODE_W] - ks[SDL_SCANCODE_S]) * DM_STICK_MAX;
    g_kbd_rx = (ks[SDL_SCANCODE_L] - ks[SDL_SCANCODE_J]) * DM_STICK_MAX; g_kbd_ry = (ks[SDL_SCANCODE_I] - ks[SDL_SCANCODE_K]) * DM_STICK_MAX;
    if (down) set_glyph(DM_GLYPH_KBD);
    pad_publish();
}

// ---- 触屏 / 鼠标 → dm_touch_set（坐标是出图画面上的 [0,1)；呈现端把画面按比例居中留边）----
// ---- Touch / mouse -> dm_touch_set (coordinates are [0,1) on the output picture; the presenter centers the picture with its aspect) ----
static struct { SDL_FingerID id; int used; float x, y; } g_fingers[16];
static void to_picture(float wx, float wy, float *px, float *py) {   // 窗口归一化 → 画面归一化 | normalized window -> normalized picture
    int ww = 0, wh = 0; SDL_GetWindowSize(g_window, &ww, &wh);
    uint64_t r = front_game_res(1); double pw = (double)(uint32_t)r, ph = (double)(r >> 32);
    if (ww <= 0 || wh <= 0 || pw <= 0 || ph <= 0) { *px = wx; *py = wy; return; }
    double s = fmin(ww / pw, wh / ph), dw = pw * s, dh = ph * s, dx = (ww - dw) / 2, dy = (wh - dh) / 2;
    *px = (float)((wx * ww - dx) / dw); *py = (float)((wy * wh - dy) / dh);
}
static void touch_publish(void) {
    dm_touch t[16]; int n = 0;
    for (int i = 0; i < 16; i++) if (g_fingers[i].used) {
        float x = g_fingers[i].x, y = g_fingers[i].y;
        if (x < 0) x = 0; if (y < 0) y = 0; if (x > 0.9999f) x = 0.9999f; if (y > 0.9999f) y = 0.9999f;
        t[n++] = (dm_touch){(uint32_t)i, x, y};
    }
    dm_touch_set(t, n);
}
static void finger(SDL_FingerID id, float x, float y, int type) {
    int slot = -1;
    for (int i = 0; i < 16; i++) if (g_fingers[i].used && g_fingers[i].id == id) slot = i;
    if (slot < 0 && type == 0) for (int i = 0; i < 16 && slot < 0; i++) if (!g_fingers[i].used) { slot = i; g_fingers[i].used = 1; g_fingers[i].id = id; }
    if (slot < 0) return;
    if (type == 2) g_fingers[slot].used = 0; else to_picture(x, y, &g_fingers[slot].x, &g_fingers[slot].y);
    touch_publish();
}

static void window_changed(void) {
    int w = 0, h = 0; SDL_Vulkan_GetDrawableSize(g_window, &w, &h);
    front_android_set_window(g_window, w, h);
    dm_linux_vk_set_window(g_window);   // 新代数：呈现端重建交换链 | new generation: the presenter rebuilds the swapchain
    SDL_DisplayMode m; int di = SDL_GetWindowDisplayIndex(g_window);
    if (di >= 0 && !SDL_GetCurrentDisplayMode(di, &m)) front_android_set_refresh((float)m.refresh_rate);
}

static void show_error(const char *msg) {
    LOG("【红】%s", msg);
    char m[2048]; snprintf(m, sizeof m, "%s\n\nRegistro / Log: %s/boot.log", msg, g_home);
    if (SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "VorteX Inferno", m, g_window)) fprintf(stderr, "%s\n", m);
}

int main(int argc, char **argv) {
    (void)argc; (void)argv;
    pick_home(); mkdirs(g_home); log_init();
    char why[1600] = "";
    SDL_SetHint(SDL_HINT_TOUCH_MOUSE_EVENTS, "0");         // 触屏不再合成鼠标事件（不然点一下报两次）| touches stop synthesizing mouse events (or a tap would be reported twice)
    SDL_SetHint(SDL_HINT_VIDEO_ALLOW_SCREENSAVER, "0");
#ifdef SDL_HINT_APP_NAME
    SDL_SetHint(SDL_HINT_APP_NAME, "VorteX Inferno");
#endif
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMECONTROLLER | SDL_INIT_EVENTS)) { LOG("【红】SDL_Init: %s", SDL_GetError()); return 1; }
    // 启动器（launcher_linux.c）：选项变成环境变量，要在 prepare 与读 DM_WINDOWED 之前 | launcher: its choices become environment variables, before prepare and before DM_WINDOWED is read
    { int dm_launcher(const char *home); if (!dm_launcher(g_home)) { SDL_Quit(); return 0; } }
    int rc = prepare(why, sizeof why);
    g_ev_failed = SDL_RegisterEvents(1);
    g_ev_rumble = SDL_RegisterEvents(1); dm_rumble_notify = rumble_notify;
    const char *ws = getenv("DM_WINDOWED");
    int windowed = ws && *ws == '1';
    Uint32 flags = SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI | (windowed ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
    if (rc) { show_error(why); SDL_Quit(); return 2; }   // 还没有窗口：消息框自己成窗 | no window yet: the message box is its own window
    g_window = SDL_CreateWindow("VorteX Inferno", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720, flags);
    if (!g_window) { char m[600]; snprintf(m, sizeof m, "No se pudo crear la ventana Vulkan / Cannot create the Vulkan window:\n%s", SDL_GetError()); show_error(m); return 1; }
    SDL_ShowCursor(windowed ? SDL_ENABLE : SDL_DISABLE);
    for (int i = 0; i < SDL_NumJoysticks(); i++) pad_open(i);
    window_changed();
    pthread_attr_t a; pthread_attr_init(&a); pthread_attr_setstacksize(&a, 8u << 20);
    pthread_t th; if (pthread_create(&th, &a, host_thread, NULL)) { show_error("No se pudo crear el hilo / Cannot create the host thread"); return 1; }
    pthread_attr_destroy(&a); pthread_detach(th);
    int mouse_down = 0;
    for (;;) {
        SDL_Event e;
        if (!SDL_WaitEventTimeout(&e, 250)) { rumble_apply(0); continue; }
        rumble_apply(0);
        if (e.type == g_ev_rumble) { atomic_store(&g_rumble_queued, 0); dm_rumble_poll(&g_rb_strong, &g_rb_weak); rumble_apply(1); continue; }
        if (e.type == g_ev_failed) { show_error(e.user.data1 ? (const char *)e.user.data1 : "?"); free(e.user.data1); dm_host_shutdown("boot failed"); _exit(3); }
        switch (e.type) {
        case SDL_QUIT: dm_host_shutdown("SDL_QUIT"); _exit(0);
        case SDL_WINDOWEVENT:
            if (e.window.event == SDL_WINDOWEVENT_SIZE_CHANGED || e.window.event == SDL_WINDOWEVENT_DISPLAY_CHANGED) window_changed();
            else if (e.window.event == SDL_WINDOWEVENT_FOCUS_GAINED) dm_focus_set(1);
            else if (e.window.event == SDL_WINDOWEVENT_FOCUS_LOST && getenv("DM_LINUX_FOCUS_PAUSE")) dm_focus_set(2);   // 缺省不暂停：gamescope 下焦点常被叠加层抢走 | no pause by default: overlays often steal focus under gamescope
            break;
        case SDL_CONTROLLERDEVICEADDED: pad_open(e.cdevice.which); pad_publish(); break;
        case SDL_CONTROLLERDEVICEREMOVED: pad_close(e.cdevice.which); break;
        case SDL_CONTROLLERBUTTONDOWN: case SDL_CONTROLLERAXISMOTION:
            for (int i = 0; i < MAXPAD; i++) if (g_pads[i] && SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(g_pads[i])) == (e.type == SDL_CONTROLLERBUTTONDOWN ? e.cbutton.which : e.caxis.which)) {
                if (e.type == SDL_CONTROLLERBUTTONDOWN || abs(e.caxis.value) > 8000) set_glyph(glyph_of(g_pads[i])); }
            pad_publish(); break;
        case SDL_CONTROLLERBUTTONUP: pad_publish(); break;
        case SDL_KEYDOWN:
            if (e.key.keysym.sym == SDLK_F11 || (e.key.keysym.sym == SDLK_RETURN && (e.key.keysym.mod & KMOD_ALT))) {
                windowed = !windowed; SDL_SetWindowFullscreen(g_window, windowed ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP); SDL_ShowCursor(windowed); break; }
            if (!e.key.repeat) key(e.key.keysym.sym, 1);
            break;
        case SDL_KEYUP: key(e.key.keysym.sym, 0); break;
        case SDL_FINGERDOWN: finger(e.tfinger.fingerId, e.tfinger.x, e.tfinger.y, 0); break;
        case SDL_FINGERMOTION: finger(e.tfinger.fingerId, e.tfinger.x, e.tfinger.y, 1); break;
        case SDL_FINGERUP: finger(e.tfinger.fingerId, e.tfinger.x, e.tfinger.y, 2); break;
        case SDL_MOUSEBUTTONDOWN: case SDL_MOUSEBUTTONUP: case SDL_MOUSEMOTION: {   // 鼠标左键当一根手指（桌面模式）| left mouse button as one finger (desktop mode)
            if ((e.type == SDL_MOUSEMOTION ? e.motion.which : e.button.which) == SDL_TOUCH_MOUSEID) break;
            if (e.type != SDL_MOUSEMOTION && e.button.button != SDL_BUTTON_LEFT) break;
            int ww = 1, wh = 1; SDL_GetWindowSize(g_window, &ww, &wh);
            int mx = e.type == SDL_MOUSEMOTION ? e.motion.x : e.button.x, my = e.type == SDL_MOUSEMOTION ? e.motion.y : e.button.y;
            if (e.type == SDL_MOUSEBUTTONDOWN) { mouse_down = 1; finger(-1, (float)mx / ww, (float)my / wh, 0); }
            else if (e.type == SDL_MOUSEBUTTONUP) { if (mouse_down) finger(-1, (float)mx / ww, (float)my / wh, 2); mouse_down = 0; }
            else if (mouse_down) finger(-1, (float)mx / ww, (float)my / wh, 1);
            break; }
        }
    }
}
