// SPDX-License-Identifier: MIT
// Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
// Multijugador: piezas comunes del protocolo del puente (dm_netprobe.c) y del launcher de Linux (launcher_linux.c).
// Solo cabecera (funciones static) para no tocar las listas de fuentes de Linux ni de Android. Ver docs/MULTIJUGADOR.md.
//  - HMAC-SHA256 para la contraseña de la partida (reto y respuesta: la contraseña nunca viaja).
//  - Motivos de rechazo con código: en el cable «#<código>|<a>|<b>»; cada lado lo traduce a su idioma (es / en).
//  - Limpieza del nombre de la partida (va dentro del anuncio «VXIN|…», separado por «|»).
// Multiplayer: pieces shared by the bridge and the Linux launcher. Header-only (static) so no source list changes on Linux or Android.
//  - HMAC-SHA256 for the game password (challenge/response: the password never travels).
//  - Coded refusal reasons: on the wire "#<code>|<a>|<b>"; each side translates it (es / en).
//  - Game-name cleanup (it goes inside the "VXIN|…" announce, '|'-separated).
#ifndef DM_NETPROTO_H
#define DM_NETPROTO_H
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Jugadores por partida contando al anfitrión: hasta 8, como el juego (7 invitados a la vez). Por defecto 4: con más, el equipo del
// anfitrión mueve el servidor de todos (zonas distintas a la vez) además de su partida, y su subida manda a cada invitado todo lo de la partida.
// Players per game, host included: up to 8 like the game; 4 by default (beyond that the host's device must be powerful).
#define DM_NET_MAX_PLAYERS 8
#define DM_NET_DEFAULT_PLAYERS 4
#define DM_NET_NAME_MAX 24          // caracteres del nombre de la partida | game-name characters
#define DM_NET_PASS_MAX 32          // caracteres de la contraseña | password characters
#define DM_NET_NONCE 16

// ---- SHA-256 / HMAC-SHA256 (FIPS 180-4, RFC 2104) ----
typedef struct { uint32_t h[8]; uint64_t n; uint8_t b[64]; uint32_t k; } dm_sha256_t;
static const uint32_t dm_sha256_K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
    0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13,
    0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
    0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };
#define DM_ROR(x, n) ((x) >> (n) | (x) << (32 - (n)))
static inline void dm_sha256_block(dm_sha256_t *s, const uint8_t *p) {
    uint32_t w[64], a[8];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (int i = 16; i < 64; i++) { uint32_t s0 = DM_ROR(w[i - 15], 7) ^ DM_ROR(w[i - 15], 18) ^ (w[i - 15] >> 3), s1 = DM_ROR(w[i - 2], 17) ^ DM_ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1; }
    memcpy(a, s->h, sizeof a);
    for (int i = 0; i < 64; i++) {
        uint32_t S1 = DM_ROR(a[4], 6) ^ DM_ROR(a[4], 11) ^ DM_ROR(a[4], 25), ch = (a[4] & a[5]) ^ (~a[4] & a[6]), t1 = a[7] + S1 + ch + dm_sha256_K[i] + w[i];
        uint32_t S0 = DM_ROR(a[0], 2) ^ DM_ROR(a[0], 13) ^ DM_ROR(a[0], 22), mj = (a[0] & a[1]) ^ (a[0] & a[2]) ^ (a[1] & a[2]), t2 = S0 + mj;
        a[7] = a[6]; a[6] = a[5]; a[5] = a[4]; a[4] = a[3] + t1; a[3] = a[2]; a[2] = a[1]; a[1] = a[0]; a[0] = t1 + t2; }
    for (int i = 0; i < 8; i++) s->h[i] += a[i];
}
#undef DM_ROR
static inline void dm_sha256_init(dm_sha256_t *s) {
    static const uint32_t h0[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    memcpy(s->h, h0, sizeof h0); s->n = 0; s->k = 0; }
static inline void dm_sha256_add(dm_sha256_t *s, const void *d, size_t n) {
    const uint8_t *p = (const uint8_t *)d; s->n += n;
    while (n) { size_t c = 64 - s->k; if (c > n) c = n; memcpy(s->b + s->k, p, c); s->k += (uint32_t)c; p += c; n -= c; if (s->k == 64) { dm_sha256_block(s, s->b); s->k = 0; } }
}
static inline void dm_sha256_end(dm_sha256_t *s, uint8_t out[32]) {
    uint64_t bits = s->n * 8; uint8_t pad = 0x80, z = 0, L[8];
    dm_sha256_add(s, &pad, 1); while (s->k != 56) dm_sha256_add(s, &z, 1);
    for (int i = 0; i < 8; i++) L[i] = (uint8_t)(bits >> (56 - 8 * i));
    dm_sha256_add(s, L, 8);
    for (int i = 0; i < 8; i++) { out[4 * i] = (uint8_t)(s->h[i] >> 24); out[4 * i + 1] = (uint8_t)(s->h[i] >> 16); out[4 * i + 2] = (uint8_t)(s->h[i] >> 8); out[4 * i + 3] = (uint8_t)s->h[i]; }
}
static inline void dm_hmac_sha256(const void *key, size_t kn, const void *msg, size_t mn, uint8_t out[32]) {
    uint8_t k[64] = {0}, ip[64], op[64], ih[32]; dm_sha256_t s;
    if (kn > 64) { dm_sha256_init(&s); dm_sha256_add(&s, key, kn); dm_sha256_end(&s, k); } else memcpy(k, key, kn);
    for (int i = 0; i < 64; i++) { ip[i] = k[i] ^ 0x36; op[i] = k[i] ^ 0x5c; }
    dm_sha256_init(&s); dm_sha256_add(&s, ip, 64); dm_sha256_add(&s, msg, mn); dm_sha256_end(&s, ih);
    dm_sha256_init(&s); dm_sha256_add(&s, op, 64); dm_sha256_add(&s, ih, 32); dm_sha256_end(&s, out);
}
// Respuesta al reto: HMAC-SHA256(clave = contraseña en UTF-8, mensaje = los 16 bytes del reto de 'W') | challenge answer
static inline void dm_net_pass_answer(const char *pass, const uint8_t nonce[DM_NET_NONCE], uint8_t out[32]) { dm_hmac_sha256(pass, strlen(pass), nonce, DM_NET_NONCE, out); }
static inline int dm_net_ct_eq(const uint8_t *a, const uint8_t *b, size_t n) { uint8_t d = 0; for (size_t i = 0; i < n; i++) d |= a[i] ^ b[i]; return d == 0; }   // tiempo constante | constant time

// ---- Motivos de rechazo | refusal reasons ----
enum { DM_NX_PROTO = 1, DM_NX_BUILD, DM_NX_PORT, DM_NX_NOTINGAME, DM_NX_ELY_GUEST, DM_NX_ELY_HOST, DM_NX_FULL, DM_NX_PASS, DM_NX_WAIT,
       DM_NX_LEVEL, DM_NX_NOHELLO, DM_NX_LOST, DM_NX_MAP, DM_NX_NOCHAR, DM_NX_NAME, DM_NX_N };
static const char *const dm_nx_es[DM_NX_N] = { "",
    "versión del multijugador distinta (anfitrión %s, tú %s): actualizad los dos a la misma versión",
    "versión del juego distinta: hace falta la misma actualización del juego en los dos",
    "versión de VorteX Inferno distinta (anfitrión %s, tú %s): actualizad los dos a la misma versión",
    "el anfitrión todavía no está en una partida",
    "tu personaje es de Elysium y la partida del anfitrión es normal: no se pueden mezclar",
    "tu personaje es normal y la partida del anfitrión es de Elysium: no se pueden mezclar",
    "la partida está llena",
    "contraseña incorrecta",
    "demasiados intentos fallidos; espera %s s y vuelve a probar",
    "tu personaje es nivel %s; esta partida pide nivel %s o más",
    "falta el saludo",
    "se perdió la conexión con el anfitrión",
    "el personaje entró antes de recibir el mapa del anfitrión; sal y vuelve a entrar en la partida",
    "el anfitrión no recibió tu personaje",
    "ya hay un personaje llamado %s en la partida" };
static const char *const dm_nx_en[DM_NX_N] = { "",
    "different multiplayer version (host %s, you %s): update both to the same version",
    "different game version: both need the same game update",
    "different VorteX Inferno version (host %s, you %s): update both to the same version",
    "the host is not in a game yet",
    "your character is Elysium and the host's game is normal: they can't be mixed",
    "your character is normal and the host's game is Elysium: they can't be mixed",
    "the game is full",
    "wrong password",
    "too many failed attempts; wait %s s and try again",
    "your character is level %s; this game requires level %s or higher",
    "missing greeting",
    "the connection to the host was lost",
    "the character entered before the host's map arrived; leave and enter the game again",
    "the host did not receive your character",
    "there is already a character named %s in the game" };
// Motivo en el cable | reason on the wire: "#<code>|<a>|<b>"
static inline void dm_nx_wire(char *o, size_t n, int code, const char *a, const char *b) { snprintf(o, n, "#%d|%s|%s", code, a ? a : "", b ? b : ""); }
// Del cable al texto (texto libre de versiones anteriores: tal cual) | wire to text (free text from older versions: as is)
static inline void dm_nx_text(char *o, size_t n, const char *wire, int es) {
    if (wire[0] != '#' || wire[1] < '0' || wire[1] > '9') { snprintf(o, n, "%s", wire); return; }
    int code = atoi(wire + 1); char a[48] = "", b[48] = ""; const char *p = strchr(wire, '|');
    if (p) { const char *q = strchr(p + 1, '|'); size_t k = q ? (size_t)(q - p - 1) : strlen(p + 1); if (k >= sizeof a) k = sizeof a - 1; memcpy(a, p + 1, k); a[k] = 0;
             if (q) snprintf(b, sizeof b, "%s", q + 1); }
    if (code <= 0 || code >= DM_NX_N) { snprintf(o, n, es ? "rechazado (motivo %d)" : "refused (reason %d)", code); return; }
    const char *f = (es ? dm_nx_es : dm_nx_en)[code];
    if (strstr(f, "%s")) { const char *s1 = strstr(f, "%s"), *s2 = strstr(s1 + 2, "%s");
        if (s2) snprintf(o, n, "%.*s%s%.*s%s%s", (int)(s1 - f), f, a, (int)(s2 - s1 - 2), s1 + 2, b, s2 + 2);
        else snprintf(o, n, "%.*s%s%s", (int)(s1 - f), f, a, s1 + 2); }
    else snprintf(o, n, "%s", f);
}
static inline int dm_nx_code(const char *wire) { return wire[0] == '#' ? atoi(wire + 1) : 0; }

// Nombre de la partida apto para el anuncio: sin «|» ni caracteres de control, espacios recortados, como mucho DM_NET_NAME_MAX caracteres (UTF-8).
// Game name fit for the announce: no '|' nor control characters, trimmed, at most DM_NET_NAME_MAX characters (UTF-8).
static inline void dm_net_clean_name(char *o, size_t n, const char *s, int maxch) {
    size_t k = 0; int ch = 0; while (*s == ' ') s++;
    while (*s && ch < maxch && k + 4 < n) {
        unsigned char c = (unsigned char)*s; int len = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 1;
        if (c < 0x20 || c == 0x7f) { s++; continue; }
        if (c == '|') { if (k && o[k - 1] != ' ') { o[k++] = ' '; ch++; } s++; continue; }
        int ok = 1; for (int i = 1; i < len; i++) if (((unsigned char)s[i] >> 6) != 2) ok = 0;
        if (!ok) { s++; continue; }
        memcpy(o + k, s, (size_t)len); k += (size_t)len; s += len; ch++;
    }
    while (k && o[k - 1] == ' ') k--; o[k] = 0;
}
#endif
