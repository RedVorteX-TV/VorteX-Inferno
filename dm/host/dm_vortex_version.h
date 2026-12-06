// Versión de VorteX Inferno (antes VorteX Inferno), la MISMA en Linux y Android (este archivo está en dm/host, que compilan las dos plataformas).
// VorteX Inferno (formerly VorteX Inferno) version, the SAME on Linux and Android (this file lives in dm/host, which both platforms compile).
//
// El multijugador solo deja unirse a dos copias con la misma DM_VORTEX_VERSION: así nadie juega con reglas, objetos o
// arreglos distintos a los del otro. SÚBELA en cada cambio que se publique (aunque parezca que no afecta a la partida) y
// también al traer cambios del port original (jhaizhou-ops).
// Multiplayer only lets two copies join when DM_VORTEX_VERSION matches, so nobody plays with different rules/items/fixes.
// BUMP IT on every published change (even if it looks unrelated to gameplay) and when pulling changes from upstream.
//
// No confundir con dm/linux/PORT_VERSION (versión del paquete/AppImage de Linux para run.sh) ni con versionName de Android:
// esas son de cada plataforma; esta es la del juego en sí y es la que tiene que coincidir entre jugadores.
#ifndef DM_VORTEX_VERSION_H
#define DM_VORTEX_VERSION_H

// Nombre del proyecto tal como lo ve el jugador (ventanas, launcher, app de Android). No usa marcas de Blizzard.
// Project name as the player sees it (windows, launcher, Android app). It uses no Blizzard trademark.
#define DM_VORTEX_NAME "VorteX Inferno"

#define DM_VORTEX_VERSION "1.2.1"   // máx. 31 caracteres (va en el saludo, campo port[32])

// Versión del protocolo del puente (formato de los mensajes 0xff 'H'/'W'/'J'/'A'/'X'/'S' y del anuncio UDP).
// Bridge protocol version (format of the 0xff messages and of the UDP announce). 2 = el saludo exige DM_VORTEX_VERSION.
// 4 = partidas con nombre, nivel mínimo, máximo y contraseña (reto 'W' → 'K'), motivos de rechazo con código, anuncio con 15 campos.
// 4 = named games, minimum level, max players and password (challenge 'W' -> 'K'), coded refusal reasons, 15-field announce.
#define DM_NET_PROTO 4

#endif
