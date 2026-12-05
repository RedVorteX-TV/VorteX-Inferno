// SPDX-License-Identifier: MIT
// Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
// Exportar / importar partidas en Linux: las mismas reglas que SaveTransfer.java del port de Android (dm/android/.../SaveTransfer.java),
// para que una copia hecha en Android se importe aquí y al revés (útil con arranque dual Android + Linux).
//  · Exportar: la carpeta de partidas entera a <destino>/save-export/<fecha-hora>/ (primero en .part, luego se renombra), con export-source.txt
//    = identificador de esta instalación (<DM_HOME>/save-transfer-id, se crea al primer exportar).
//  · Importar desde una carpeta (una copia exportada o cualquier carpeta con partidas; también la capa <fecha-hora>/ de una exportación): se
//    AÑADE lo que no hay: carpetas de personaje (<nombre>/<nombre>.d2s), carpetas de alijo compartido (ModernSharedStash…/*.d2i), Settings y el
//    archivo del alijo de crónicas (*.swvault). Un personaje con el mismo nombre no se importa (se avisa); un alijo compartido que ya existe se
//    fusiona al abrir el alijo en partida (bandeja _cloudinbox, formato de dm_cloudsync.c, igual que en Android); la lista de Elíseo
//    (sw_elysium.txt) se ajusta solo para los personajes importados. Si falla a medias, se deshace lo añadido. La carpeta de origen no se toca.
// Solo se usa desde el launcher, antes de que el juego monte las partidas.
// Save export / import on Linux: the same rules as the Android port's SaveTransfer.java, so a backup made on Android imports here and the other
// way round (handy with an Android + Linux dual boot). Export copies the whole saves folder to <dest>/save-export/<date-time>/ (written as .part,
// then renamed) with export-source.txt = this install's id. Import from a folder ADDS what is missing: character folders, shared stash folders,
// Settings and the Chronicle stash side file; a character whose name is taken is skipped (and reported); a shared stash that already exists is
// merged in game through the _cloudinbox (dm_cloudsync.c format, as on Android); the Elysium list is set only for the imported characters. A failure
// halfway takes back what was added. The source folder is left untouched. Used only from the launcher, before the game mounts the saves.
#include "save_transfer.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#define ID_FILE "save-transfer-id"
#define SOURCE_FILE "export-source.txt"
#define ELYSIUM "sw_elysium.txt"
#define INBOX "_cloudinbox"

// ---- SHA-256 (dominio público, compacta) | SHA-256 (public domain, compact) ----
typedef struct { uint32_t h[8]; uint64_t len; uint8_t buf[64]; size_t n; } sha256_t;
static const uint32_t K[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
#define ROR(x, n) ((x) >> (n) | (x) << (32 - (n)))
static void sha_block(sha256_t *s, const uint8_t *p) {
    uint32_t w[64], a, b, c, d, e, f, g, h;
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; i++) w[i] = w[i - 16] + (ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ w[i - 15] >> 3) + w[i - 7] + (ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ w[i - 2] >> 10);
    a = s->h[0]; b = s->h[1]; c = s->h[2]; d = s->h[3]; e = s->h[4]; f = s->h[5]; g = s->h[6]; h = s->h[7];
    for (int i = 0; i < 64; i++) {
        uint32_t t1 = h + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i], t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
    }
    s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d; s->h[4] += e; s->h[5] += f; s->h[6] += g; s->h[7] += h;
}
static void sha_init(sha256_t *s) { static const uint32_t i0[8] = {0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19}; memcpy(s->h, i0, sizeof i0); s->len = 0; s->n = 0; }
static void sha_update(sha256_t *s, const void *d, size_t n) {
    const uint8_t *p = d; s->len += n;
    while (n) { size_t k = 64 - s->n < n ? 64 - s->n : n; memcpy(s->buf + s->n, p, k); s->n += k; p += k; n -= k; if (s->n == 64) { sha_block(s, s->buf); s->n = 0; } }
}
static void sha_final(sha256_t *s, char hex[65]) {
    uint64_t bits = s->len * 8; uint8_t pad = 0x80, z = 0; sha_update(s, &pad, 1);
    while (s->n != 56) sha_update(s, &z, 1);
    uint8_t L[8]; for (int i = 0; i < 8; i++) L[i] = (uint8_t)(bits >> (56 - 8 * i)); sha_update(s, L, 8);
    for (int i = 0; i < 8; i++) snprintf(hex + 8 * i, 9, "%08x", s->h[i]);
}

// ---- archivos | files ----
static int is_dir(const char *p) { struct stat st; return !stat(p, &st) && S_ISDIR(st.st_mode); }
static int is_file(const char *p) { struct stat st; return !stat(p, &st) && S_ISREG(st.st_mode); }
static int exists(const char *p) { struct stat st; return !lstat(p, &st); }
static void join(char *o, size_t n, const char *a, const char *b) { snprintf(o, n, "%s/%s", a, b); }
static int ends(const char *s, const char *x) { size_t a = strlen(s), b = strlen(x); return a >= b && !strcmp(s + a - b, x); }
static int starts(const char *s, const char *x) { return !strncmp(s, x, strlen(x)); }
static int mkdirs(const char *p) {
    char t[ST_PATH]; snprintf(t, sizeof t, "%s", p);
    for (char *q = t + 1; *q; q++) if (*q == '/') { *q = 0; if (mkdir(t, 0755) && errno != EEXIST) return -1; *q = '/'; }
    return mkdir(t, 0755) && errno != EEXIST ? -1 : 0;
}
static int cmp_str(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }
// Nombres de una carpeta, ordenados (sin . ni ..); devuelve el número, -1 si no se puede leer | sorted names of a folder; -1 when unreadable
static int list_dir(const char *d, char ***out) {
    DIR *dir = opendir(d); if (!dir) return -1;
    int n = 0, cap = 16; char **v = malloc(cap * sizeof *v); struct dirent *e;
    while ((e = readdir(dir))) { if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        if (n == cap) { cap *= 2; v = realloc(v, cap * sizeof *v); } v[n++] = strdup(e->d_name); }
    closedir(dir); qsort(v, n, sizeof *v, cmp_str); *out = v; return n;
}
static void free_list(char **v, int n) { for (int i = 0; i < n; i++) free(v[i]); free(v); }
static int delete_tree(const char *p) {
    struct stat st; if (lstat(p, &st)) return errno == ENOENT ? 0 : -1;
    if (S_ISDIR(st.st_mode)) { char **v; int n = list_dir(p, &v); if (n < 0) return -1;
        for (int i = 0; i < n; i++) { char c[ST_PATH]; join(c, sizeof c, p, v[i]); if (delete_tree(c)) { free_list(v, n); return -1; } }
        free_list(v, n); return rmdir(p); }
    return unlink(p);
}
static int copy_file(const char *a, const char *b) {
    int in = open(a, O_RDONLY), out = in < 0 ? -1 : open(b, O_WRONLY | O_CREAT | O_TRUNC, 0644), ok = in >= 0 && out >= 0;
    char buf[1 << 16]; ssize_t r;
    while (ok && (r = read(in, buf, sizeof buf)) > 0) if (write(out, buf, r) != r) ok = 0;
    if (in >= 0) close(in);
    if (out >= 0 && close(out)) ok = 0;
    if (ok) { struct stat st; if (!stat(a, &st)) { struct timespec ts[2] = { st.st_atim, st.st_mtim }; utimensat(AT_FDCWD, b, ts, 0); } }
    return ok ? 0 : -1;
}
static int copy_tree(const char *a, const char *b) {
    if (is_dir(a)) {
        if (!is_dir(b) && mkdirs(b)) return -1;
        char **v; int n = list_dir(a, &v); if (n < 0) return -1;
        for (int i = 0; i < n; i++) { char x[ST_PATH], y[ST_PATH]; join(x, sizeof x, a, v[i]); join(y, sizeof y, b, v[i]); if (copy_tree(x, y)) { free_list(v, n); return -1; } }
        free_list(v, n); return 0;
    }
    return copy_file(a, b);
}
static int has_files(const char *d) {
    char **v; int n = list_dir(d, &v); if (n < 0) return 0; int r = 0;
    for (int i = 0; i < n && !r; i++) { char c[ST_PATH]; join(c, sizeof c, d, v[i]); r = is_file(c) || (is_dir(c) && has_files(c)); }
    free_list(v, n); return r;
}
static char *slurp(const char *p, size_t *len) {
    FILE *f = fopen(p, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET); if (n < 0) { fclose(f); return NULL; }
    char *b = malloc((size_t)n + 1); if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
    fclose(f); if (b) { b[n] = 0; if (len) *len = (size_t)n; } return b;
}
static int write_text(const char *p, const char *t) { FILE *f = fopen(p, "wb"); if (!f) return -1; int ok = fputs(t, f) >= 0; return fclose(f) || !ok ? -1 : 0; }
static void trim(char *s) { size_t n = strlen(s); while (n && (s[n - 1] == '\n' || s[n - 1] == '\r' || s[n - 1] == ' ')) s[--n] = 0; }
static void unused(char *o, size_t n, const char *base) {   // base, o base-2, base-3… que no exista (ni su .part) | a name not taken
    snprintf(o, n, "%s", base);
    for (int i = 2;; i++) { char p[ST_PATH]; snprintf(p, sizeof p, "%s.part", o); if (!exists(o) && !exists(p)) return; snprintf(o, n, "%s-%d", base, i); }
}
static void append(char *b, size_t n, const char *name) { size_t l = strlen(b); snprintf(b + l, n - l, "%s%s", l ? ", " : "", name); }

// ---- qué es cada cosa | what each thing is ----
static int is_character(const char *dir) { char p[ST_PATH]; const char *nm = strrchr(dir, '/'); nm = nm ? nm + 1 : dir; snprintf(p, sizeof p, "%s/%s.d2s", dir, nm); return is_dir(dir) && is_file(p); }
static int is_vault(const char *f) { const char *n = strrchr(f, '/'); n = n ? n + 1 : f; return is_file(f) && ends(n, ".swvault") && (starts(n, "ModernSharedStash") || starts(n, "SharedStash")); }
static int is_stash(const char *dir) {
    const char *n = strrchr(dir, '/'); n = n ? n + 1 : dir; if (!starts(n, "ModernSharedStash") || !is_dir(dir)) return 0;
    char **v; int k = list_dir(dir, &v), r = 0; if (k < 0) return 0;
    for (int i = 0; i < k && !r; i++) { char c[ST_PATH]; join(c, sizeof c, dir, v[i]); r = is_file(c) && ends(v[i], ".d2i"); }
    free_list(v, k); return r;
}
int st_looks_like_saves(const char *dir) {
    char **v; int n = list_dir(dir, &v), r = 0; if (n < 0) return 0;
    for (int i = 0; i < n && !r; i++) { char c[ST_PATH]; join(c, sizeof c, dir, v[i]);
        r = is_vault(c) || (is_dir(c) && (is_character(c) || is_stash(c) || !strcmp(v[i], "Settings"))); }
    free_list(v, n); return r;
}
int st_saves_root(const char *dir, char *out, size_t n) {
    if (st_looks_like_saves(dir)) { snprintf(out, n, "%s", dir); return 1; }
    char **v; int k = list_dir(dir, &v); if (k < 0) return 0;
    int dirs = 0; char only[ST_PATH] = "";
    for (int i = 0; i < k; i++) { char c[ST_PATH]; join(c, sizeof c, dir, v[i]); if (is_dir(c)) { dirs++; snprintf(only, sizeof only, "%s", c); } }
    free_list(v, k);
    if (dirs == 1 && st_looks_like_saves(only)) { snprintf(out, n, "%s", only); return 1; }
    return 0;
}
int st_count_characters(const char *root) {
    char **v; int n = list_dir(root, &v), c = 0; if (n < 0) return 0;
    for (int i = 0; i < n; i++) { char p[ST_PATH]; join(p, sizeof p, root, v[i]); c += is_character(p); }
    free_list(v, n); return c;
}

// ---- identificador de esta instalación | this install's id ----
static void id_path(const char *save, char *o, size_t n) {   // junto a la carpeta de partidas | next to the saves folder
    char d[ST_PATH]; snprintf(d, sizeof d, "%s", save); char *s = strrchr(d, '/'); if (s) *s = 0; else snprintf(d, sizeof d, ".");
    join(o, n, d, ID_FILE);
}
static int install_id(const char *save, char *id, size_t n) {
    char p[ST_PATH]; id_path(save, p, sizeof p); char *t = slurp(p, NULL);
    if (t) { trim(t); if (*t) { snprintf(id, n, "%s", t); free(t); return 0; } free(t); }
    unsigned char r[16]; FILE *f = fopen("/dev/urandom", "rb"); if (!f || fread(r, 1, 16, f) != 16) { if (f) fclose(f); return -1; } fclose(f);
    r[6] = (r[6] & 0x0f) | 0x40; r[8] = (r[8] & 0x3f) | 0x80;   // UUID v4 como en Java | UUID v4 as in Java
    snprintf(id, n, "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x", r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7], r[8], r[9], r[10], r[11], r[12], r[13], r[14], r[15]);
    char line[80]; snprintf(line, sizeof line, "%s\n", id); return write_text(p, line);
}
static int from_this_install(const char *root, const char *save) {
    char a[ST_PATH], b[ST_PATH]; join(a, sizeof a, root, SOURCE_FILE); id_path(save, b, sizeof b);
    char *x = slurp(a, NULL), *y = x ? slurp(b, NULL) : NULL; int r = 0;
    if (x && y) { trim(x); trim(y); r = *x && !strcmp(x, y); }
    free(x); free(y); return r;
}

// ---- exportar | export ----
int st_export(const char *save, const char *dest_base, const char *stamp, char *where, size_t wn, char *err, size_t en) {
    if (!has_files(save)) return ST_EXPORT_EMPTY;
    char id[64]; if (install_id(save, id, sizeof id)) { snprintf(err, en, "no se pudo crear %s", ID_FILE); return ST_FAILED; }
    char dir[ST_PATH], target[ST_PATH], part[ST_PATH], src[ST_PATH];
    join(dir, sizeof dir, dest_base, "save-export"); if (mkdirs(dir)) { snprintf(err, en, "mkdir %s: %s", dir, strerror(errno)); return ST_FAILED; }
    char b[ST_PATH]; join(b, sizeof b, dir, stamp); unused(target, sizeof target, b); snprintf(part, sizeof part, "%s.part", target);
    delete_tree(part);
    if (copy_tree(save, part)) { snprintf(err, en, "copia: %s", strerror(errno)); delete_tree(part); return ST_FAILED; }
    join(src, sizeof src, part, SOURCE_FILE); char line[80]; snprintf(line, sizeof line, "%s\n", id);
    if (write_text(src, line) || rename(part, target)) { snprintf(err, en, "%s", strerror(errno)); delete_tree(part); return ST_FAILED; }
    sync();
    snprintf(where, wn, "%s", target); return ST_EXPORTED;
}

// ---- importar | import ----
// Lista de Elíseo: para los personajes importados, la de la copia; los demás nombres de aquí se quedan igual y en su orden
// The Elysium list: from the backup for the imported characters; the other names here stay, in their order
typedef struct { char path[ST_PATH]; char *before; int had; int changed; } list_before;
static int read_list(const char *p, char ***out) {
    char *t = slurp(p, NULL); int n = 0, cap = 8; char **v = malloc(cap * sizeof *v);
    if (t) { char *s = t, *nl; while (*s) { nl = strchr(s, '\n'); if (nl) *nl = 0; size_t l = strlen(s); if (l && s[l - 1] == '\r') s[l - 1] = 0;
                 if (*s) { if (n == cap) { cap *= 2; v = realloc(v, cap * sizeof *v); } v[n++] = strdup(s); } if (!nl) break; s = nl + 1; } free(t); }
    *out = v; return n;
}
static int in_list(char **v, int n, const char *s) { for (int i = 0; i < n; i++) if (!strcmp(v[i], s)) return 1; return 0; }
static int elysium(const char *root, const char *save, char **chars, int nc, list_before *lb) {
    lb->changed = 0; if (!nc) return 0;
    char bp[ST_PATH]; join(bp, sizeof bp, root, ELYSIUM); join(lb->path, sizeof lb->path, save, ELYSIUM);
    char **bk, **ph; int nb = read_list(bp, &bk), np = read_list(lb->path, &ph), no = 0; char **out = malloc((np + nc + 1) * sizeof *out);
    for (int i = 0; i < np; i++) if (!in_list(chars, nc, ph[i])) out[no++] = ph[i];
    for (int i = 0; i < nc; i++) if (in_list(bk, nb, chars[i])) out[no++] = chars[i];
    int same = no == np; for (int i = 0; same && i < no; i++) same = !strcmp(out[i], ph[i]);
    int rc = 0;
    if (!same) {
        lb->had = is_file(lb->path); lb->before = lb->had ? slurp(lb->path, NULL) : NULL; lb->changed = 1;
        if (!no) rc = unlink(lb->path) && errno != ENOENT ? -1 : 0;
        else { size_t L = 1; for (int i = 0; i < no; i++) L += strlen(out[i]) + 1; char *t = malloc(L); t[0] = 0;
               for (int i = 0; i < no; i++) { strcat(t, out[i]); strcat(t, "\n"); }
               char tmp[ST_PATH]; snprintf(tmp, sizeof tmp, "%s.tmp", lb->path); rc = write_text(tmp, t) || rename(tmp, lb->path) ? -1 : 0; unlink(tmp); free(t); }
    }
    free(out); free_list(bk, nb); free_list(ph, np); return rc;
}
static void elysium_restore(list_before *lb) {
    if (!lb->changed) return;
    if (lb->had && lb->before) write_text(lb->path, lb->before); else unlink(lb->path);
}
static void le(FILE *f, uint64_t v, int n) { for (int i = 0; i < n; i++) fputc((int)(v >> (8 * i)) & 0xff, f); }
typedef struct { char path[ST_PATH], rel[512]; } pfile;
static int collect(const char *p, const char *rel, pfile **v, int *n, int *cap) {
    if (is_dir(p)) { char **l; int k = list_dir(p, &l); if (k < 0) return -1;
        for (int i = 0; i < k; i++) { char c[ST_PATH], r[512]; join(c, sizeof c, p, l[i]); snprintf(r, sizeof r, "%s/%s", rel, l[i]); if (collect(c, r, v, n, cap)) { free_list(l, k); return -1; } }
        free_list(l, k); return 0; }
    if (!is_file(p)) return 0;
    if (*n == *cap) { *cap = *cap ? *cap * 2 : 16; *v = realloc(*v, *cap * sizeof **v); }
    snprintf((*v)[*n].path, ST_PATH, "%s", p); snprintf((*v)[*n].rel, 512, "%s", rel); (*n)++; return 0;
}
static int cmp_rel(const void *a, const void *b) { return strcmp(((const pfile *)a)->rel, ((const pfile *)b)->rel); }
// El alijo de la copia a la bandeja de fusión: <save>/_cloudinbox/<ms>-import/{mine.pack, import.sha256} | the backup's stash into the merge inbox
static int queue_merge(const char *save, char **stashes, int ns, char **vaults, int nv, char *err, size_t en) {
    pfile *v = NULL; int n = 0, cap = 0;
    for (int i = 0; i < ns; i++) { const char *b = strrchr(stashes[i], '/'); if (collect(stashes[i], b ? b + 1 : stashes[i], &v, &n, &cap)) { free(v); snprintf(err, en, "list"); return -1; } }
    for (int i = 0; i < nv; i++) { const char *b = strrchr(vaults[i], '/'); if (n == cap) { cap = cap ? cap * 2 : 16; v = realloc(v, cap * sizeof *v); }
        snprintf(v[n].path, ST_PATH, "%s", vaults[i]); snprintf(v[n].rel, 512, "%s", b ? b + 1 : vaults[i]); n++; }
    if (n > 64) { free(v); snprintf(err, en, "stash files %d", n); return -1; }
    qsort(v, n, sizeof *v, cmp_rel);
    char **data = calloc(n ? n : 1, sizeof *data); size_t *len = calloc(n ? n : 1, sizeof *len); sha256_t s; sha_init(&s); int rc = -1; uint8_t z = 0;
    for (int i = 0; i < n; i++) { data[i] = slurp(v[i].path, &len[i]); if (!data[i]) { snprintf(err, en, "read %s", v[i].rel); goto out; }
        sha_update(&s, v[i].rel, strlen(v[i].rel)); sha_update(&s, &z, 1); sha_update(&s, data[i], len[i]); sha_update(&s, &z, 1); }
    char digest[65]; sha_final(&s, digest);
    char inbox[ST_PATH]; join(inbox, sizeof inbox, save, INBOX);
    { char **l; int k = list_dir(inbox, &l);
      for (int i = 0; i < k; i++) { char h[ST_PATH]; snprintf(h, sizeof h, "%s/%s/import.sha256", inbox, l[i]); char *t = slurp(h, NULL);
          if (t) { trim(t); int same = !strcmp(t, digest); free(t); if (same) { free_list(l, k); rc = ST_MERGE_ALREADY; goto out; } } }
      if (k >= 0) free_list(l, k); }
    struct timeval tv; gettimeofday(&tv, NULL); uint64_t now = (uint64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000;
    char base[ST_PATH], entry[ST_PATH], part[ST_PATH]; snprintf(base, sizeof base, "%s/%llu-import", inbox, (unsigned long long)now);
    unused(entry, sizeof entry, base); snprintf(part, sizeof part, "%s.part", entry);
    delete_tree(part); if (mkdirs(part)) { snprintf(err, en, "mkdir %s", part); goto out; }
    { char pk[ST_PATH]; join(pk, sizeof pk, part, "mine.pack"); FILE *f = fopen(pk, "wb"); if (!f) { snprintf(err, en, "write pack"); goto out; }
      fwrite("SWPK1\n\0\0", 1, 8, f); le(f, now, 8); le(f, 0, 4); le(f, (uint64_t)n, 4);
      for (int i = 0; i < n; i++) { size_t pl = strlen(v[i].rel); if (pl >= 256) { fclose(f); snprintf(err, en, "path %s", v[i].rel); goto out; }
          struct stat st; uint64_t mt = stat(v[i].path, &st) ? 0 : (uint64_t)st.st_mtim.tv_sec * 1000 + st.st_mtim.tv_nsec / 1000000;
          le(f, pl, 2); fwrite(v[i].rel, 1, pl, f); le(f, mt, 8); le(f, len[i], 4); fwrite(data[i], 1, len[i], f); }
      if (fclose(f)) { snprintf(err, en, "write pack"); goto out; } }
    { char h[ST_PATH], t[80]; join(h, sizeof h, part, "import.sha256"); snprintf(t, sizeof t, "%s\n", digest); if (write_text(h, t)) { snprintf(err, en, "write digest"); goto out; } }
    if (rename(part, entry)) { delete_tree(part); snprintf(err, en, "rename %s", entry); goto out; }
    rc = ST_MERGE_QUEUED;
out:
    for (int i = 0; i < n; i++) free(data[i]);
    free(data); free(len); free(v); return rc;
}

int st_import(const char *save, const char *root, st_result *r) {
    memset(r, 0, sizeof *r); r->merge = ST_MERGE_NONE;
    char **list; int nl = list_dir(root, &list);
    if (nl < 0) { snprintf(r->err, sizeof r->err, "no se puede leer %s", root); return r->kind = ST_FAILED; }
    if (!is_dir(save) && mkdirs(save)) { free_list(list, nl); snprintf(r->err, sizeof r->err, "mkdir %s", save); return r->kind = ST_FAILED; }
    char part[ST_PATH]; snprintf(part, sizeof part, "%s.import.part", save); delete_tree(part);
    char **placed = calloc(nl + 1, sizeof *placed), **stashes = calloc(nl + 1, sizeof *stashes), **vaults = calloc(nl + 1, sizeof *vaults), **chars = calloc(nl + 1, sizeof *chars);
    int np = 0, ns = 0, nv = 0, nc = 0, fail = 0; list_before lb = { .changed = 0 };
    for (int i = 0; i < nl && !fail; i++) {
        char c[ST_PATH], dst[ST_PATH], tmp[ST_PATH]; join(c, sizeof c, root, list[i]); join(dst, sizeof dst, save, list[i]); join(tmp, sizeof tmp, part, list[i]);
        if (is_vault(c)) {   // archivo del alijo de crónicas | the Chronicle stash side file
            if (exists(dst)) { size_t a, b; char *x = slurp(c, &a), *y = slurp(dst, &b); int same = x && y && a == b && !memcmp(x, y, a); free(x); free(y); if (!same) vaults[nv++] = strdup(c); continue; }
            if (mkdirs(part) || copy_tree(c, tmp) || rename(tmp, dst)) { fail = 1; snprintf(r->err, sizeof r->err, "%s: %s", list[i], strerror(errno)); break; }
            placed[np++] = strdup(dst); append(r->added, sizeof r->added, list[i]); continue;
        }
        if (!is_dir(c) || !(is_character(c) || is_stash(c) || !strcmp(list[i], "Settings"))) continue;
        if (exists(dst) && is_stash(c)) { stashes[ns++] = strdup(c); continue; }
        if (exists(dst)) { append(r->skipped, sizeof r->skipped, list[i]); continue; }
        if (mkdirs(part) || copy_tree(c, tmp) || rename(tmp, dst)) { fail = 1; snprintf(r->err, sizeof r->err, "%s: %s", list[i], strerror(errno)); break; }
        placed[np++] = strdup(dst); append(r->added, sizeof r->added, list[i]);
        if (is_character(c)) chars[nc++] = strdup(list[i]);
    }
    delete_tree(part);
    if (!fail && elysium(root, save, chars, nc, &lb)) { fail = 1; snprintf(r->err, sizeof r->err, "%s", ELYSIUM); }
    if (!fail) {
        if (!ns && !nv) r->merge = ST_MERGE_NONE;
        else if (from_this_install(root, save)) r->merge = ST_MERGE_SAME_INSTALL;
        else { int m = queue_merge(save, stashes, ns, vaults, nv, r->err, sizeof r->err); if (m < 0) fail = 1; else r->merge = m; }
    }
    if (fail) {   // deshacer lo añadido | take back what was added
        char kept[sizeof r->skipped] = "";
        for (int i = 0; i < np; i++) { delete_tree(placed[i]); if (exists(placed[i])) { const char *b = strrchr(placed[i], '/'); append(kept, sizeof kept, b ? b + 1 : placed[i]); } }
        elysium_restore(&lb);
        if (*kept) { snprintf(r->skipped, sizeof r->skipped, "%s", kept); r->kind = ST_IMPORT_PARTIAL; } else r->kind = ST_FAILED;
        r->added[0] = 0;
    } else { r->kind = ST_IMPORTED; sync(); }
    for (int i = 0; i < np; i++) free(placed[i]);
    for (int i = 0; i < ns; i++) free(stashes[i]);
    for (int i = 0; i < nv; i++) free(vaults[i]);
    for (int i = 0; i < nc; i++) free(chars[i]);
    free(placed); free(stashes); free(vaults); free(chars); free(lb.before); free_list(list, nl);
    return r->kind;
}
