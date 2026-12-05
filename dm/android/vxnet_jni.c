// SPDX-License-Identifier: MIT
// Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
// VorteX Inferno — multijugador desde el launcher de Android (clase NetTools): lo mismo que hace el launcher de Linux en C.
//  - nativeCheck: comprueba con el anfitrión, en una conexión corta y con el mismo saludo que el juego (H → W → K → k/X), que se puede
//    entrar (versión, partida llena, contraseña, esperas...). Acepta lo mismo que DM_NET_JOIN: código de partida, IPv4:puerto,
//    [IPv6]:puerto o nombre:puerto (dm_online.h). Igual que net_check/net_talk de dm/linux/launcher_linux.c.
//  - nativeOpen / nativeClose: abrir el puerto en el router (PCP / NAT-PMP / UPnP) y armar el código de partida, para enseñarlo antes
//    de jugar. Si al final no se juega abierto a Internet, se cierra. Si se juega, el juego vuelve a abrirlo y lo renueva él mismo.
// Va dentro de libpackbuild (ya se carga en el launcher) para no añadir otra biblioteca. Sin dm_online.h compila igual, sin el online.
// Android launcher multiplayer helpers (NetTools): pre-join check with the host using the game's own handshake, and opening the router port
// to show the game code before playing. Same as the Linux launcher. Lives in libpackbuild; builds without dm_online.h too.
#include <jni.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/socket.h>

#include "../host/dm_netproto.h"
#include "../host/dm_vortex_version.h"
#include "../host/game_addrs.h"
#if __has_include("../host/dm_online.h")   // VX_ONLINE (docs/ONLINE.md)
#include "../host/dm_online.h"
#endif

static int nc_frame(int fd, uint8_t *b, uint32_t cap, uint32_t *n) {   // un marco (u32 longitud + datos) | one frame
    uint8_t h[4]; for (uint32_t k = 0; k < 4; ) { ssize_t g = recv(fd, h + k, 4 - k, 0); if (g <= 0) return -1; k += (uint32_t)g; }
    uint32_t L = h[0] | h[1] << 8 | h[2] << 16 | (uint32_t)h[3] << 24; if (!L || L > 0x10000) return -1;
    for (uint32_t k = 0; k < L; ) {
        uint8_t junk[256]; uint8_t *dst = k < cap ? b + k : junk;
        uint32_t want = k < cap ? (L - k < cap - k ? L - k : cap - k) : (L - k < sizeof junk ? L - k : (uint32_t)sizeof junk);
        ssize_t g = recv(fd, dst, want, 0); if (g <= 0) return -1; k += (uint32_t)g; }
    *n = L < cap ? L : cap; return 0;
}
static void nc_send(int fd, const uint8_t *p, uint32_t n) {
    uint8_t m[128] = {n & 0xff, n >> 8 & 0xff, 0, 0}; if (n > sizeof m - 4) return; memcpy(m + 4, p, n); send(fd, m, n + 4, MSG_NOSIGNAL); }

// 0 se puede entrar, 1 hace falta contraseña, -1 no contesta, -2 rechazo (why), -3 código o dirección que no se entiende
// 0 ok, 1 needs a password, -1 no answer, -2 refused (why), -3 unreadable code or address
static int net_check(const char *target, const char *pass, int es, char *why, size_t wn) {
    int fd = -1;
#ifdef VX_ONLINE
    struct sockaddr_storage as[4]; socklen_t al[4]; int na = vxo_resolve(target, as, al, 4);
    for (int i = 0; i < na && fd < 0; i++) fd = vxo_connect_to(&as[i], al[i], 3000);
    if (fd < 0) return na ? -1 : -3;
#else
    char ip[64]; snprintf(ip, sizeof ip, "%s", target); char *c = strrchr(ip, ':'); if (!c) return -3; *c = 0; int port = atoi(c + 1);
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons((uint16_t)port)}; if (port <= 0 || inet_pton(AF_INET, ip, &a.sin_addr) != 1) return -3;
    fd = socket(AF_INET, SOCK_STREAM, 0); if (fd < 0) return -1;
    fcntl(fd, F_SETFL, O_NONBLOCK);
    if (connect(fd, (struct sockaddr *)&a, sizeof a) && errno != EINPROGRESS) { close(fd); return -1; }
    struct pollfd pf = {fd, POLLOUT, 0}; int err = 0; socklen_t el = sizeof err;
    if (poll(&pf, 1, 3000) != 1 || getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &el) || err) { close(fd); return -1; }
    fcntl(fd, F_SETFL, 0);
#endif
    int one = 1, res = -1; setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
    struct timeval tv = {3, 0}; setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
    uint8_t h[2 + 1 + 40 + 32 + 16] = {0xff, 'H', DM_NET_PROTO};
    strncpy((char *)h + 3, GAME_BUILD_ID_main, 39); strncpy((char *)h + 43, DM_VORTEX_VERSION, 31); strncpy((char *)h + 75, "android", 15);
    nc_send(fd, h, sizeof h);
    uint8_t b[256]; uint32_t n; int sent_k = 0;
    for (int guard = 0; guard < 32; guard++) {
        if (nc_frame(fd, b, sizeof b, &n)) break;
        if (n < 2 || b[0] != 0xff) continue;   // ping u otros | pings or others
        if (b[1] == 'X') { char raw[200]; uint32_t k = n - 2 < sizeof raw - 1 ? n - 2 : (uint32_t)sizeof raw - 1; memcpy(raw, b + 2, k); raw[k] = 0; dm_nx_text(why, wn, raw, es); res = -2; break; }
        if (b[1] == 'k') { res = 0; break; }
        if (b[1] == 'W' && n >= 2 + 3 + 16 + 4 + DM_NET_NONCE + 2 && !sent_k) {
            if (!b[41]) { res = 0; break; }   // sin contraseña | no password
            if (!pass) { res = 1; break; }
            uint8_t k[2 + 32] = {0xff, 'K'}; dm_net_pass_answer(pass, b + 25, k + 2); nc_send(fd, k, sizeof k); sent_k = 1; continue; }
        if (b[1] == 'W') { res = 0; break; }   // anfitrión de otro protocolo: que lo diga el juego | other protocol: the game will say
    }
    shutdown(fd, SHUT_RDWR); close(fd); return res;
}

JNIEXPORT jstring JNICALL Java_tv_redvortex_inferno_NetTools_nativeCheck(JNIEnv *env, jclass cls, jstring target, jstring pass, jboolean es) {
    (void)cls; char why[300] = "", out[340];
    const char *t = (*env)->GetStringUTFChars(env, target, NULL); const char *p = pass ? (*env)->GetStringUTFChars(env, pass, NULL) : NULL;
    int r = t ? net_check(t, p, es, why, sizeof why) : -3;
    if (t) (*env)->ReleaseStringUTFChars(env, target, t); if (p) (*env)->ReleaseStringUTFChars(env, pass, p);
    snprintf(out, sizeof out, "%d\t%s", r, why);
    return (*env)->NewStringUTF(env, out);
}

#ifdef VX_ONLINE
static vxo_map_t g_map;
#endif
// ok4 \t código4 \t ok6 \t código6 \t cgnat \t por qué (es) \t por qué (en) \t cómo ; "" si el online no está compilado | "" without VX_ONLINE
JNIEXPORT jstring JNICALL Java_tv_redvortex_inferno_NetTools_nativeOpen(JNIEnv *env, jclass cls, jint port) {
    (void)cls; (void)port;
#ifdef VX_ONLINE
    vxo_status_t st; vxo_open(port, &st, &g_map); char out[600];
    snprintf(out, sizeof out, "%d\t%s\t%d\t%s\t%d\t%s\t%s\t%s", st.ok4, st.code4, st.ok6, st.code6, st.cgnat, st.why, st.why_en, st.how4);
    return (*env)->NewStringUTF(env, out);
#else
    return (*env)->NewStringUTF(env, "");
#endif
}
JNIEXPORT void JNICALL Java_tv_redvortex_inferno_NetTools_nativeClose(JNIEnv *env, jclass cls, jint port) {
    (void)env; (void)cls; (void)port;
#ifdef VX_ONLINE
    vxo_close(port, &g_map);
#endif
}
JNIEXPORT jboolean JNICALL Java_tv_redvortex_inferno_NetTools_nativeHasOnline(JNIEnv *env, jclass cls) {
    (void)env; (void)cls;
#ifdef VX_ONLINE
    return JNI_TRUE;
#else
    return JNI_FALSE;
#endif
}
