// SPDX-License-Identifier: MIT
// Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
// ============================================================================================================================
// ONLINE POR INTERNET SIN SERVIDORES (VX_ONLINE) — todo lo hacen los propios jugadores. Ver docs/ONLINE.md.
// INTERNET PLAY WITHOUT SERVERS (VX_ONLINE) — the players' own devices do everything. See docs/ONLINE.md.
//
// - El anfitrión abre él mismo su puerto TCP en su router: PCP (RFC 6887) → NAT-PMP (RFC 6886) → UPnP-IGD (SSDP + SOAP), y mira si
//   tiene IPv6 global. Con eso arma un CÓDIGO DE PARTIDA (su IP pública + puerto, en base32 con comprobación) que pasa a su amigo
//   por privado (mensaje, voz...). No hay lista pública, ni servidor de partidas, ni relé, ni nada del proyecto en Internet.
// - El invitado escribe o pega el código (o «IP:puerto», «[IPv6]:puerto», «nombre:puerto») y el puente conecta directo.
// - Solo habla con el router de la propia casa (puerta de enlace / multidifusión local). No contacta con ningún otro equipo.
// - CGNAT (operador que comparte IP, típico en datos móviles): el router no puede abrir nada hacia Internet; se avisa y queda IPv6
//   (si la red lo deja entrar) o una VPN entre los dos (Tailscale/ZeroTier, cosa de los jugadores).
//
// QUITARLO DEL PROYECTO: borrar este archivo. Todo lo demás lo usa con `#if __has_include("dm_online.h")` y compila igual sin él
// (git grep -n VX_ONLINE muestra cada bloque, por si también se quieren limpiar). No toca listas de fuentes ni el protocolo del puente.
// TO REMOVE IT: delete this file. Everything else uses it through `#if __has_include("dm_online.h")` and builds the same without it.
//
// Solo cabecera (funciones static), POSIX puro: Linux y Android (NDK) por igual. Bloqueante: llamar desde un hilo propio.
// Header-only (static functions), plain POSIX: Linux and Android alike. Blocking: call it from a thread of its own.
// ============================================================================================================================
#ifndef DM_ONLINE_H
#define DM_ONLINE_H
#define VX_ONLINE 1
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <time.h>
#include <unistd.h>
#include <netdb.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>

#ifndef VXO_LOG   // quien lo incluye puede definirlo antes (p. ej. al LOG del juego) | the includer may define it first
#define VXO_LOG(...) ((void)0)
#endif
#define VXO_LEASE 3600            // s que dura la apertura en el router; se renueva cada VXO_RENEW | router lease, renewed every VXO_RENEW
#define VXO_RENEW 900
#define VXO_DESC "VorteX Inferno"  // nombre de la regla en la lista del router | rule name in the router's list

typedef struct {
    int ok4, port4, cgnat; char ext4[16], how4[24];   // IPv4 pública alcanzable (puerto externo) y cómo se abrió | public IPv4 and how
    int ok6, port6; char ip6[48];                    // IPv6 global del equipo (entrar depende del cortafuegos del router) | global IPv6
    char code4[40], code6[64];                       // códigos para compartir ("" si no hay) | codes to share
    char why[200];                                   // qué falló (es) | what failed (es)
    char why_en[200];
} vxo_status_t;

// ---------------------------------------------------------------------------------------------------------------------------
// Código de partida: Crockford base32 de {etiqueta, IP, puerto, CRC-8}. «VX-XXXX-XXXX-XXXXX» (IPv4, 13 cifras) o 32 cifras (IPv6).
// Se lee sin mayúsculas ni guiones; O→0, I/L→1. | Game code: Crockford base32 of {tag, IP, port, CRC-8}; case/dash-insensitive.
// ---------------------------------------------------------------------------------------------------------------------------
static const char vxo_b32[] = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
static inline uint8_t vxo_crc8(const uint8_t *p, size_t n) { uint8_t c = 0x5a; while (n--) { c ^= *p++; for (int i = 0; i < 8; i++) c = (uint8_t)(c & 0x80 ? (c << 1) ^ 0x07 : c << 1); } return c; }
static inline void vxo_code_make(char *o, size_t on, const void *ip, int v6, int port) {
    uint8_t b[20]; size_t n = 0; b[n++] = v6 ? 0x36 : 0x34; memcpy(b + n, ip, v6 ? 16 : 4); n += v6 ? 16 : 4; b[n++] = (uint8_t)(port >> 8); b[n++] = (uint8_t)port;
    b[n] = vxo_crc8(b, n); n++;
    char d[40]; size_t k = 0; uint32_t acc = 0; int bits = 0;
    for (size_t i = 0; i < n; i++) { acc = acc << 8 | b[i]; bits += 8; while (bits >= 5) { d[k++] = vxo_b32[(acc >> (bits - 5)) & 31]; bits -= 5; } }
    if (bits) d[k++] = vxo_b32[(acc << (5 - bits)) & 31];
    d[k] = 0; size_t L = (size_t)snprintf(o, on, "VX");
    for (size_t i = 0; i < k && L + 2 < on; i++) { if (i % 4 == 0 && !(v6 == 0 && i == 12)) o[L++] = '-'; o[L++] = d[i]; }   // IPv4: el último grupo lleva 5
    o[L < on ? L : on - 1] = 0;
}
// Devuelve 4 o 6 (y la IP en ip[16], puerto) si es un código válido; 0 si no | returns 4 or 6 for a valid code, 0 otherwise
static inline int vxo_code_read(const char *s, uint8_t ip[16], int *port) {
    char d[80]; size_t k = 0;
    for (; *s && k < sizeof d - 1; s++) { char c = *s; if (c >= 'a' && c <= 'z') c -= 32; if (c == '-' || c == ' ' || c == '.') continue;
        if (c == 'O') { c = '0'; } else if (c == 'I' || c == 'L') { c = '1'; } else if (c == 'U') { return 0; }
        d[k++] = c; }
    d[k] = 0; const char *p = d; if (k >= 2 && p[0] == 'V' && p[1] == 'X') p += 2; size_t m = strlen(p);
    if (m != 13 && m != 32) return 0;
    uint8_t b[24]; size_t n = 0; uint32_t acc = 0; int bits = 0;
    for (size_t i = 0; i < m; i++) { const char *q = strchr(vxo_b32, p[i]); if (!q || !*q) return 0; acc = acc << 5 | (uint32_t)(q - vxo_b32); bits += 5;
        if (bits >= 8) { b[n++] = (uint8_t)(acc >> (bits - 8)); bits -= 8; } }
    int v6 = m == 32; size_t want = v6 ? 20 : 8; if (n < want || b[0] != (v6 ? 0x36 : 0x34) || vxo_crc8(b, want - 1) != b[want - 1]) return 0;
    memcpy(ip, b + 1, v6 ? 16 : 4); *port = b[v6 ? 17 : 5] << 8 | b[v6 ? 18 : 6]; return *port ? (v6 ? 6 : 4) : 0;
}
// Destino del invitado: código, «IPv4:puerto», «[IPv6]:puerto», IPv6 suelta o «nombre:puerto» (DNS dinámico, Tailscale...). Puerto por
// defecto 4000. Rellena hasta `max` direcciones; devuelve cuántas. | guest target: code, ip:port, [v6]:port or name:port
static inline int vxo_resolve(const char *in, struct sockaddr_storage *out, socklen_t *outlen, int max) {
    while (*in == ' ') in++; uint8_t ip[16]; int port, n = 0, v = vxo_code_read(in, ip, &port);
    if (v == 4) { struct sockaddr_in *a = (struct sockaddr_in *)&out[0]; memset(a, 0, sizeof *out); a->sin_family = AF_INET; memcpy(&a->sin_addr, ip, 4); a->sin_port = htons((uint16_t)port); outlen[0] = sizeof *a; return 1; }
    if (v == 6) { struct sockaddr_in6 *a = (struct sockaddr_in6 *)&out[0]; memset(a, 0, sizeof *out); a->sin6_family = AF_INET6; memcpy(&a->sin6_addr, ip, 16); a->sin6_port = htons((uint16_t)port); outlen[0] = sizeof *a; return 1; }
    char h[256]; snprintf(h, sizeof h, "%s", in); h[strcspn(h, " \r\n")] = 0; const char *ps = "4000"; char *host = h;
    if (h[0] == '[') { char *e = strchr(h, ']'); if (!e) return 0; *e = 0; host = h + 1; if (e[1] == ':') ps = e + 2; }
    else { char *c = strchr(h, ':'); if (c && !strchr(c + 1, ':')) { *c = 0; ps = c + 1; } }   // con más de un «:» es una IPv6 sin puerto
    struct addrinfo hint = {0}, *res = NULL, *r; hint.ai_socktype = SOCK_STREAM; hint.ai_flags = 0;   // sin AI_ADDRCONFIG: dejaba fuera «[::1]» y las IPv6 numéricas sin red IPv6
    if (getaddrinfo(host, ps, &hint, &res) || !res) return 0;
    for (r = res; r && n < max; r = r->ai_next) if ((r->ai_family == AF_INET || r->ai_family == AF_INET6) && r->ai_addrlen <= sizeof *out) { memcpy(&out[n], r->ai_addr, r->ai_addrlen); outlen[n++] = (socklen_t)r->ai_addrlen; }
    freeaddrinfo(res); return n;
}
static inline int vxo_connect_to(const struct sockaddr_storage *a, socklen_t al, int ms) {   // connect con tope de tiempo | connect with timeout
    int fd = socket(a->ss_family, SOCK_STREAM, 0); if (fd < 0) return -1; int fl = fcntl(fd, F_GETFL); fcntl(fd, F_SETFL, fl | O_NONBLOCK);
    if (connect(fd, (const struct sockaddr *)a, al) && errno != EINPROGRESS) { close(fd); return -1; }
    struct pollfd pf = {fd, POLLOUT, 0}; int err = 0; socklen_t el = sizeof err;
    if (poll(&pf, 1, ms) != 1 || getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &el) || err) { close(fd); return -1; }
    fcntl(fd, F_SETFL, fl); return fd;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Red local: IP de este equipo hacia la ruta por defecto y puerta de enlace | local IP toward the default route and the gateway
// ---------------------------------------------------------------------------------------------------------------------------
static inline int vxo_private4(uint32_t h) {   // h en orden de host | host order
    return (h >> 24) == 10 || (h >> 24) == 127 || (h >> 24) == 0 || (h >> 20) == 0xac1 || (h >> 16) == 0xc0a8 || (h >> 16) == 0xa9fe || (h >> 22) == (0x64400000u >> 22);
}
static inline int vxo_local4(struct in_addr *o) {   // UDP «connect» a una IP de documentación: no sale ningún paquete, solo elige ruta
    int s = socket(AF_INET, SOCK_DGRAM, 0); if (s < 0) return -1; struct sockaddr_in d = {.sin_family = AF_INET, .sin_port = htons(9)};
    inet_pton(AF_INET, "192.0.2.1", &d.sin_addr); struct sockaddr_in me; socklen_t ml = sizeof me; int r = -1;
    if (!connect(s, (struct sockaddr *)&d, sizeof d) && !getsockname(s, (struct sockaddr *)&me, &ml)) { *o = me.sin_addr; r = 0; }
    close(s); return r;
}
static inline int vxo_gateway4(struct in_addr local, struct in_addr *gw) {
    FILE *f = fopen("/proc/net/route", "r");   // Linux; en Android puede estar cerrado: entonces se prueba la .1 de la red local
    if (f) { char l[256]; unsigned d, g, fl; char ifn[64]; if (fgets(l, sizeof l, f)) while (fgets(l, sizeof l, f))
            if (sscanf(l, "%63s %x %x %x", ifn, &d, &g, &fl) == 4 && d == 0 && g && (fl & 2)) { gw->s_addr = g; fclose(f); return 0; }
        fclose(f); }
    gw->s_addr = htonl((ntohl(local.s_addr) & 0xffffff00u) | 1); return 0;
}
static inline int vxo_udp_ask(struct in_addr gw, const uint8_t *q, size_t qn, uint8_t *r, size_t rn, int want_op) {   // 5351, 3 intentos
    int s = socket(AF_INET, SOCK_DGRAM, 0); if (s < 0) return -1; struct sockaddr_in d = {.sin_family = AF_INET, .sin_port = htons(5351), .sin_addr = gw};
    if (connect(s, (struct sockaddr *)&d, sizeof d)) { close(s); return -1; }
    for (int t = 250, i = 0; i < 3; i++, t *= 2) { if (send(s, q, qn, 0) < 0) break; struct pollfd pf = {s, POLLIN, 0};
        while (poll(&pf, 1, t) == 1) { ssize_t k = recv(s, r, rn, 0); if (k >= 4 && r[1] == want_op) { close(s); return (int)k; } if (k < 0) break; } }
    close(s); return -1;
}

// ---- PCP (RFC 6887), MAP de TCP | PCP MAP for TCP ----
static inline int vxo_pcp(struct in_addr gw, struct in_addr local, int port, int lease, int *ext_port, char ext[16]) {
    uint8_t q[60] = {2, 1}; q[4] = (uint8_t)(lease >> 24); q[5] = (uint8_t)(lease >> 16); q[6] = (uint8_t)(lease >> 8); q[7] = (uint8_t)lease;
    q[18] = q[19] = 0xff; memcpy(q + 20, &local, 4);
    static uint8_t nonce[12]; static int have; if (!have) { int f = open("/dev/urandom", O_RDONLY); if (f >= 0) { if (read(f, nonce, 12) != 12) {} close(f); } have = 1; }
    memcpy(q + 24, nonce, 12); q[36] = 6; q[40] = (uint8_t)(port >> 8); q[41] = (uint8_t)port; q[42] = (uint8_t)(port >> 8); q[43] = (uint8_t)port;
    q[54] = q[55] = 0xff;   // IP externa sugerida ::ffff:0.0.0.0 | suggested external ::ffff:0.0.0.0
    uint8_t r[1100]; int k = vxo_udp_ask(gw, q, sizeof q, r, sizeof r, 0x81);
    if (k < 60 || r[0] != 2 || r[3] != 0 || memcmp(r + 24, nonce, 12)) return -1;
    *ext_port = r[42] << 8 | r[43]; inet_ntop(AF_INET, r + 56, ext, 16); return 0;
}
// ---- NAT-PMP (RFC 6886) ----
static inline int vxo_natpmp(struct in_addr gw, int port, int lease, int *ext_port, char ext[16]) {
    uint8_t q[12] = {0, 2, 0, 0, (uint8_t)(port >> 8), (uint8_t)port, (uint8_t)(port >> 8), (uint8_t)port, (uint8_t)(lease >> 24), (uint8_t)(lease >> 16), (uint8_t)(lease >> 8), (uint8_t)lease}, r[64];
    int k = vxo_udp_ask(gw, q, sizeof q, r, sizeof r, 130); if (k < 16 || r[0] != 0 || r[2] || r[3]) return -1; *ext_port = r[10] << 8 | r[11];
    uint8_t q2[2] = {0, 0}; k = vxo_udp_ask(gw, q2, 2, r, sizeof r, 128); if (k < 12 || r[2] || r[3]) { ext[0] = 0; return 0; }
    inet_ntop(AF_INET, r + 8, ext, 16); return 0;
}

// ---- UPnP-IGD: SSDP en la red local, descripción por HTTP y SOAP AddPortMapping / GetExternalIPAddress ----
typedef struct { char host[64], st[96], path[256]; int port; struct in_addr local; } vxo_igd_t;
static inline int vxo_url(const char *u, char *host, size_t hn, int *port, char *path, size_t pn) {
    if (strncasecmp(u, "http://", 7)) return -1; u += 7; const char *sl = strchr(u, '/'), *e = sl ? sl : u + strlen(u);
    const char *c = memchr(u, ':', (size_t)(e - u)); size_t L = (size_t)((c ? c : e) - u); if (!L || L >= hn) return -1;
    memcpy(host, u, L); host[L] = 0; *port = c ? atoi(c + 1) : 80; snprintf(path, pn, "%s", sl ? sl : "/"); return 0;
}
static inline int vxo_http(const char *host, int port, const char *req, size_t rl, char *out, size_t on, struct in_addr *local) {
    struct sockaddr_storage a; memset(&a, 0, sizeof a); struct sockaddr_in *a4 = (struct sockaddr_in *)&a; a4->sin_family = AF_INET; a4->sin_port = htons((uint16_t)port);
    if (inet_pton(AF_INET, host, &a4->sin_addr) != 1) return -1;
    { uint32_t h = ntohl(a4->sin_addr.s_addr); if (!vxo_private4(h)) return -1; }   // solo routers de la red local | local routers only
    int fd = vxo_connect_to(&a, sizeof *a4, 2000); if (fd < 0) return -1;
    if (local) { struct sockaddr_in me; socklen_t ml = sizeof me; if (!getsockname(fd, (struct sockaddr *)&me, &ml)) *local = me.sin_addr; }
    struct timeval tv = {3, 0}; setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv); setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof tv);
    if (send(fd, req, rl, MSG_NOSIGNAL) != (ssize_t)rl) { close(fd); return -1; }
    size_t n = 0; ssize_t k; while (n + 1 < on && (k = recv(fd, out + n, on - 1 - n, 0)) > 0) n += (size_t)k; out[n] = 0; close(fd);
    char *body = strstr(out, "\r\n\r\n"); if (!body) return -1; body += 4;
    int status = 0; sscanf(out, "HTTP/%*s %d", &status);
    if (strcasestr(out, "transfer-encoding: chunked") && strcasestr(out, "transfer-encoding: chunked") < body) {   // quitar trozos | dechunk
        char *w = body, *r = body; for (;;) { char *e; unsigned long cl = strtoul(r, &e, 16); if (e == r) break; r = strstr(e, "\r\n"); if (!r) break; r += 2;
            if (!cl || r + cl > out + n) break; memmove(w, r, cl); w += cl; r += cl + 2; } *w = 0; }
    memmove(out, body, strlen(body) + 1); return status;
}
static inline int vxo_xml(const char *s, const char *tag, char *o, size_t on) {   // texto de <tag>…</tag> (sin prefijo de espacio de nombres)
    char a[64]; snprintf(a, sizeof a, "%s>", tag); const char *p = s;
    while ((p = strstr(p, a))) { if (p > s && (p[-1] == '<' || p[-1] == ':')) { const char *b = p + strlen(a), *e = strchr(b, '<'); if (!e) return -1;
            size_t L = (size_t)(e - b); while (L && (*b == ' ' || *b == '\n' || *b == '\r' || *b == '\t')) { b++; L--; } while (L && (b[L - 1] == ' ' || b[L - 1] == '\n' || b[L - 1] == '\r')) L--;
            if (L >= on) L = on - 1; memcpy(o, b, L); o[L] = 0; return 0; } p += strlen(a); }
    return -1;
}
static inline int vxo_igd_find(vxo_igd_t *g) {
    int s = socket(AF_INET, SOCK_DGRAM, 0); if (s < 0) return -1; unsigned char ttl = 2; setsockopt(s, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof ttl);
    struct sockaddr_in m = {.sin_family = AF_INET, .sin_port = htons(1900)}; inet_pton(AF_INET, "239.255.255.250", &m.sin_addr);
    static const char *const sts[] = {"urn:schemas-upnp-org:device:InternetGatewayDevice:1", "urn:schemas-upnp-org:device:InternetGatewayDevice:2",
                                      "urn:schemas-upnp-org:service:WANIPConnection:1", "urn:schemas-upnp-org:service:WANPPPConnection:1"};
    char locs[8][256]; int nl = 0;
    for (int round = 0; round < 2 && !nl; round++) {
        for (unsigned i = 0; i < sizeof sts / sizeof *sts; i++) { char q[300]; int L = snprintf(q, sizeof q, "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\nST: %s\r\n\r\n", sts[i]);
            sendto(s, q, (size_t)L, 0, (struct sockaddr *)&m, sizeof m); }
        struct timespec t0; clock_gettime(CLOCK_MONOTONIC, &t0);
        for (;;) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); long left = 2500 - ((t.tv_sec - t0.tv_sec) * 1000 + (t.tv_nsec - t0.tv_nsec) / 1000000); if (left <= 0) break;
            struct pollfd pf = {s, POLLIN, 0}; if (poll(&pf, 1, (int)left) != 1) break; char r[1500]; ssize_t k = recv(s, r, sizeof r - 1, 0); if (k <= 0) break; r[k] = 0;
            char *lo = strcasestr(r, "\nlocation:"); if (!lo) continue; lo += 10; while (*lo == ' ') lo++; size_t L = strcspn(lo, "\r\n"); if (L >= 256) continue;
            char u[256]; memcpy(u, lo, L); u[L] = 0; int dup = 0; for (int j = 0; j < nl; j++) dup |= !strcmp(locs[j], u); if (!dup && nl < 8) snprintf(locs[nl++], 256, "%s", u); } }
    close(s);
    if (!nl) VXO_LOG("online: UPnP: ningún router contestó a la búsqueda SSDP");
    for (int i = 0; i < nl; i++) {
        char host[64], path[256], req[600], *doc = malloc(65536); int port; if (!doc) break;
        if (vxo_url(locs[i], host, sizeof host, &port, path, sizeof path)) { free(doc); continue; }
        int L = snprintf(req, sizeof req, "GET %s HTTP/1.1\r\nHost: %s:%d\r\nConnection: close\r\n\r\n", path, host, port);
        if (vxo_http(host, port, req, (size_t)L, doc, 65536, &g->local) != 200) { free(doc); VXO_LOG("online: UPnP: no pude leer la descripción %s", locs[i]); continue; }
        static const char *const want[] = {"urn:schemas-upnp-org:service:WANIPConnection:2", "urn:schemas-upnp-org:service:WANIPConnection:1", "urn:schemas-upnp-org:service:WANPPPConnection:1"};
        for (unsigned w = 0; w < 3; w++) { char *p = strstr(doc, want[w]); if (!p) continue; char cu[256];
            if (vxo_xml(p, "controlURL", cu, sizeof cu)) continue;
            snprintf(g->st, sizeof g->st, "%s", want[w]);
            if (!strncasecmp(cu, "http://", 7)) { if (vxo_url(cu, g->host, sizeof g->host, &g->port, g->path, sizeof g->path)) continue; }
            else { snprintf(g->host, sizeof g->host, "%s", host); g->port = port; snprintf(g->path, sizeof g->path, "%s%s", cu[0] == '/' ? "" : "/", cu); }
            VXO_LOG("online: UPnP: router %s:%d (%s)", g->host, g->port, g->st); free(doc); return 0; }
        free(doc);
    }
    return -1;
}
static inline int vxo_soap(const vxo_igd_t *g, const char *action, const char *args, char *out, size_t on) {
    char body[1500], *req = malloc(3000); if (!req) return -1;
    int bl = snprintf(body, sizeof body, "<?xml version=\"1.0\"?>\r\n<s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\">"
                      "<s:Body><u:%s xmlns:u=\"%s\">%s</u:%s></s:Body></s:Envelope>\r\n", action, g->st, args, action);
    int L = snprintf(req, 3000, "POST %s HTTP/1.1\r\nHost: %s:%d\r\nContent-Type: text/xml; charset=\"utf-8\"\r\nSOAPAction: \"%s#%s\"\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s",
                     g->path, g->host, g->port, g->st, action, bl, body);
    int st = vxo_http(g->host, g->port, req, (size_t)L, out, on, NULL); free(req); return st;
}
static inline int vxo_upnp(vxo_igd_t *g, int port, int lease, int *ext_port, char ext[16]) {
    char out[8192], a[700], ip[16]; inet_ntop(AF_INET, &g->local, ip, sizeof ip);
    for (int i = 0; i < 6; i++) {   // si el puerto externo ya es de otro equipo (718), se prueba otro | try another external port on conflict
        int ep = port + i * 100, ls = lease;
        for (int pass = 0; pass < 2; pass++) {
            snprintf(a, sizeof a, "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort><NewProtocol>TCP</NewProtocol><NewInternalPort>%d</NewInternalPort>"
                     "<NewInternalClient>%s</NewInternalClient><NewEnabled>1</NewEnabled><NewPortMappingDescription>" VXO_DESC "</NewPortMappingDescription>"
                     "<NewLeaseDuration>%d</NewLeaseDuration>", ep, port, ip, ls);
            int st = vxo_soap(g, "AddPortMapping", a, out, sizeof out);
            if (st == 200) { *ext_port = ep; ext[0] = 0; char e[64];
                if (vxo_soap(g, "GetExternalIPAddress", "", out, sizeof out) == 200 && !vxo_xml(out, "NewExternalIPAddress", e, sizeof e)) snprintf(ext, 16, "%.15s", e);
                return 0; }
            char ec[16] = ""; vxo_xml(out, "errorCode", ec, sizeof ec); VXO_LOG("online: UPnP: AddPortMapping %d → HTTP %d, error %s", ep, st, ec[0] ? ec : "-");
            if (!strcmp(ec, "725") && ls) { ls = 0; continue; }   // solo admite reglas permanentes | only permanent leases
            if (strcmp(ec, "718")) return -1;   // otro error: no insistir | other error: give up
            break; }
    }
    return -1;
}
static inline int vxo_upnp_del(const vxo_igd_t *g, int ext_port) {
    char a[300], out[2048]; snprintf(a, sizeof a, "<NewRemoteHost></NewRemoteHost><NewExternalPort>%d</NewExternalPort><NewProtocol>TCP</NewProtocol>", ext_port);
    return vxo_soap(g, "DeletePortMapping", a, out, sizeof out) == 200 ? 0 : -1;
}

// ---- IPv6 global del equipo (sin NAT: el puerto es el mismo) | global IPv6 of this device (no NAT: same port) ----
static inline int vxo_global6(char *o, size_t on) {
    struct ifaddrs *ifs = NULL; int ok = 0; if (getifaddrs(&ifs)) return 0;
    for (struct ifaddrs *i = ifs; i && !ok; i = i->ifa_next) {
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET6 || !(i->ifa_flags & IFF_UP) || (i->ifa_flags & IFF_LOOPBACK)) continue;
        const uint8_t *b = ((struct sockaddr_in6 *)i->ifa_addr)->sin6_addr.s6_addr; if ((b[0] & 0xe0) != 0x20) continue;   // 2000::/3
        if (!strncmp(i->ifa_name, "tailscale", 9) || !strncmp(i->ifa_name, "zt", 2) || !strncmp(i->ifa_name, "docker", 6) || !strncmp(i->ifa_name, "podman", 6)) continue;
        inet_ntop(AF_INET6, b, o, (socklen_t)on); ok = 1; }
    freeifaddrs(ifs); return ok;
}

// ---------------------------------------------------------------------------------------------------------------------------
// Abrir (o renovar) el puerto TCP `port` hacia Internet y armar los códigos. Devuelve 1 si hay algo que compartir.
// Open (or renew) TCP `port` toward the Internet and build the codes. Returns 1 if there is something to share.
// ---------------------------------------------------------------------------------------------------------------------------
typedef struct { int how; struct in_addr gw; vxo_igd_t igd; int ext_port; } vxo_map_t;   // how: 0 nada, 1 sin NAT, 2 PCP, 3 NAT-PMP, 4 UPnP
static inline int vxo_open(int port, vxo_status_t *st, vxo_map_t *mp) {
    memset(st, 0, sizeof *st); struct in_addr local;
    if (vxo_local4(&local)) { snprintf(st->why, sizeof st->why, "sin conexión IPv4"); snprintf(st->why_en, sizeof st->why_en, "no IPv4 connection"); }
    else if (!vxo_private4(ntohl(local.s_addr))) {   // IP pública en el propio equipo: no hay router en medio
        st->ok4 = 1; st->port4 = port; inet_ntop(AF_INET, &local, st->ext4, sizeof st->ext4); snprintf(st->how4, sizeof st->how4, "IP pública directa"); mp->how = 1; }
    else {
        int ep = 0; char ext[16] = "", me[16]; vxo_gateway4(local, &mp->gw); char gws[16]; inet_ntop(AF_INET, &mp->gw, gws, sizeof gws); inet_ntop(AF_INET, &local, me, sizeof me);
        if (mp->how != 4 && !vxo_pcp(mp->gw, local, port, VXO_LEASE, &ep, ext)) { mp->how = 2; snprintf(st->how4, sizeof st->how4, "PCP"); }
        else if (mp->how != 4 && !vxo_natpmp(mp->gw, port, VXO_LEASE, &ep, ext)) { mp->how = 3; snprintf(st->how4, sizeof st->how4, "NAT-PMP"); }
        else { if (mp->how != 4 && vxo_igd_find(&mp->igd)) mp->how = 0; else if (!vxo_upnp(&mp->igd, port, VXO_LEASE, &ep, ext)) { mp->how = 4; snprintf(st->how4, sizeof st->how4, "UPnP"); } else mp->how = 0; }
        VXO_LOG("online: puerta de enlace %s, equipo %s → %s (puerto externo %d, IP externa %s)", gws, me, mp->how ? st->how4 : "nada abierto", ep, ext[0] ? ext : "?");
        if (mp->how) {
            struct in_addr e; uint32_t h = ext[0] && inet_pton(AF_INET, ext, &e) == 1 ? ntohl(e.s_addr) : 0;
            if (!h) { snprintf(st->why, sizeof st->why, "el router abrió el puerto pero no dijo su IP pública"); snprintf(st->why_en, sizeof st->why_en, "the router opened the port but did not give its public IP"); }
            else if (vxo_private4(h)) { st->cgnat = 1;
                snprintf(st->why, sizeof st->why, "tu operador comparte la IP (CGNAT, %s): desde Internet no se puede entrar por IPv4", ext);
                snprintf(st->why_en, sizeof st->why_en, "your provider shares the IP (CGNAT, %s): IPv4 can't be reached from the Internet", ext); }
            else { st->ok4 = 1; st->port4 = ep; mp->ext_port = ep; snprintf(st->ext4, sizeof st->ext4, "%s", ext); } }
        else { snprintf(st->why, sizeof st->why, "el router no deja abrir puertos (activa UPnP o NAT-PMP en el router, o ábrelo a mano: TCP %d → %s)", port, me);
            snprintf(st->why_en, sizeof st->why_en, "the router does not allow opening ports (enable UPnP or NAT-PMP on it, or forward TCP %d → %s by hand)", port, me); }
    }
    if (st->ok4) { struct in_addr e; inet_pton(AF_INET, st->ext4, &e); vxo_code_make(st->code4, sizeof st->code4, &e, 0, st->port4); }
    if (vxo_global6(st->ip6, sizeof st->ip6)) { st->ok6 = 1; st->port6 = port; struct in6_addr e; inet_pton(AF_INET6, st->ip6, &e); vxo_code_make(st->code6, sizeof st->code6, &e, 1, port); }
    return st->ok4 || st->ok6;
}
// Cerrar lo abierto en el router (si se sabe cómo) | close what was opened on the router
static inline void vxo_close(int port, vxo_map_t *mp) {
    int ep; char ext[16]; struct in_addr local;
    if (mp->how == 2 && !vxo_local4(&local)) vxo_pcp(mp->gw, local, port, 0, &ep, ext);
    else if (mp->how == 3) vxo_natpmp(mp->gw, port, 0, &ep, ext);
    else if (mp->how == 4 && mp->ext_port) vxo_upnp_del(&mp->igd, mp->ext_port);
    mp->how = 0;
}
#endif
