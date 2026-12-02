# Multijugador (D2R Vortex) — experimental

Puente de red propio en `dm/host/dm_netprobe.c`. El juego de Switch no trae TCP/IP utilizable, así que el port conecta
el servidor de partida que ya corre dentro del juego del anfitrión con el cliente del invitado.

## Uso (lanzador de Linux)

- **Multijugador → Crear partida**: el juego escucha en TCP 4000 y anuncia la partida en la red local (UDP 4001).
  La ayuda del lanzador muestra tu IP local para quien quiera unirse a mano.
- **Multijugador → Unirse**: al pulsar Jugar aparece la lista de partidas de la red local, o una dirección manual
  (editor con la cruceta; se recuerda en `launcher.cfg` como `net_addr=`). Sirve para Tailscale/VPN.
- La opción no se recuerda entre arranques: siempre empieza en «No».

Variables equivalentes (para otras plataformas o pruebas): `DM_NET_HOST=<puerto>`, `DM_NET_JOIN=<ip:puerto>`,
`DM_NET_ANNOUNCE=0` (no anunciar), `DM_NETPROBE=<archivo>` (registro de tráfico).

Requisitos: misma versión del juego (`GAME_BUILD_ID`) y del protocolo del puente. Un invitado cada vez.
Personajes de Elysium y normales no se mezclan (el anfitrión lo rechaza).

## Protocolo (v1)

TCP, tramas `u32 LE longitud + bytes` (máx. 0x10000). Primer byte de control:

| Trama | Sentido | Contenido |
|---|---|---|
| `H` | invitado → anfitrión | u8 proto, build[40] @3, port[32] @43, plataforma[16] @75 |
| `W` | anfitrión → invitado | u8 proto, en_partida, elysium, nombre[16] |
| `J` | invitado → anfitrión | u8 elysium, nombre[16] (cuando ya conoce su personaje) |
| `A` / `X`+motivo | anfitrión → invitado | aceptado / rechazado |
| `0xff 'S'`+d2s | anfitrión → invitado | copia del personaje del invitado (el anfitrión es la autoridad) |

El resto son paquetes del juego tal cual (C2S hacia el anfitrión, S2C hacia el invitado).

Anuncio LAN (UDP 4001, cada segundo, difusión y 127.0.0.1):
`D2RV|proto|puerto|en_partida|elysium|lleno|personaje|plataforma`.

## Guardado

- El anfitrión guarda al invitado al recoger objetos (máx. cada 5 s), al salir y al perder la conexión, y le envía el `.d2s`.
- Mientras está unido, el invitado descarta sus propias escrituras locales del personaje y solo acepta las copias del anfitrión.
- Si se pierde el anfitrión, el invitado hace «Guardar y salir».

## Pendiente

Probar entre dos dispositivos reales; Android (permiso INTERNET, pantalla propia, relay para CGNAT);
dejar de ejecutar la partida local «fantasma» del invitado.
