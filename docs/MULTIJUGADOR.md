# Multijugador (VorteX Inferno) — experimental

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

Requisitos: misma versión del juego (`GAME_BUILD_ID`), del protocolo del puente (`DM_NET_PROTO`) y de **VorteX Inferno**
(`DM_VORTEX_VERSION`). Un invitado cada vez.

### Versión de VorteX Inferno

Está en `dm/host/dm_vortex_version.h`, un único archivo que compilan Linux y Android: las dos plataformas tienen
**la misma** versión y pueden jugar juntas si coincide. El anfitrión rechaza a un invitado con otra versión
(«versión de VorteX Inferno distinta (anfitrión X, invitado Y)») y el lanzador marca esas partidas como «otra versión» y no deja
unirse. **Hay que subirla en cada cambio que se publique** (y al traer cambios del port original), para que nunca se
mezclen copias con reglas, objetos o arreglos distintos. No es la versión del paquete de Linux (`dm/linux/PORT_VERSION`)
ni el `versionName` de Android, que son de cada plataforma.
Personajes de Elysium y normales no se mezclan (el anfitrión lo rechaza).

## Protocolo (v2)

TCP, tramas `u32 LE longitud + bytes` (máx. 0x10000). Primer byte de control:

| Trama | Sentido | Contenido |
|---|---|---|
| `H` | invitado → anfitrión | u8 proto, build[40] @3, versión Vortex[32] @43, plataforma[16] @75 |
| `W` | anfitrión → invitado | u8 proto, en_partida, elysium, nombre[16] |
| `J` | invitado → anfitrión | u8 elysium, nombre[16] (cuando ya conoce su personaje) |
| `A` / `X`+motivo | anfitrión → invitado | aceptado / rechazado |
| `0xff 'S'`+d2s | anfitrión → invitado | copia del personaje del invitado (el anfitrión es la autoridad) |
| `0xff 'P'` | los dos sentidos | ping: u8 respuesta (0 pregunta, 1 respuesta), u64 LE marca de tiempo en ns del que pregunta. Se contesta al momento desde el hilo de recepción (sin pasar por la cola del juego) devolviendo la misma marca con respuesta = 1. Cada lado manda uno por segundo y registra cada 5 s `[netbridge] red: ping mín/media/máx` y el estado de la cola. Un lado que no lo conozca lo ignora (no hace falta subir `DM_NET_PROTO`). |

El resto son paquetes del juego tal cual (C2S hacia el anfitrión, S2C hacia el invitado). Cada trama sale con **una sola**
llamada (`sendmsg` con cabecera y datos; antes eran dos `send()`, y con `TCP_NODELAY` cada mensaje salía en dos paquetes).

### Encontrar partidas en la red local (UDP 4001)

**Anuncio** (anfitrión, cada segundo): a 255.255.255.255:4001, a la difusión de **cada** interfaz IPv4 activa (`getifaddrs`) y a
127.0.0.1:4001. Texto ASCII sin fin de línea:
`VXIN|proto|puerto|en_partida|elysium|lleno|personaje|plataforma|versión` (el personaje puede ir vacío).
Desde la 1.1.0 la etiqueta es `VXIN` (antes era otra; las versiones tienen que coincidir igualmente para jugar juntos).

**Pregunta y respuesta** (desde la 1.1.0 de VorteX Inferno con esta tanda): el que busca partidas manda cada segundo el texto
`VXIN?` (5 bytes, sin nada más) por difusión a 255.255.255.255:4001 y a la difusión de cada interfaz, **desde el mismo socket UDP
con el que escucha** (en Linux, el ligado al puerto 4001 con `SO_REUSEADDR`). El anfitrión escucha también en el 4001
(`SO_REUSEADDR`, compartido con un launcher en el mismo equipo) y, a cada `VXIN?`, contesta con el mismo texto del anuncio
**directamente** (unicast) a la IP y el puerto de origen de la pregunta. Todo lo que no empiece por `VXIN?` se ignora en el
anfitrión, y el que busca ignora sus propias preguntas (no empiezan por `VXIN|`). Con un lado de antes no se rompe nada: sigue
habiendo difusión.
Por qué: la difusión en wifi se pierde a ratos (ahorro de energía, filtrado de difusión en Android aunque se tenga el
`MulticastLock`); la respuesta directa no, y llega en cuanto se pregunta.

**Caducidad de la lista:** una partida se quita si no se oye ni su anuncio ni su respuesta en **10 s** (antes 4 s: con el anuncio
cada segundo bastaban cuatro paquetes perdidos para que parpadeara). Linux y Android usan los dos 10 s.

## Guardado

- El anfitrión guarda al invitado al recoger objetos (0,5 s después; como mucho uno cada 2 s por jugador), al salir y al perder la conexión, y le envía el `.d2s`. Si el anfitrión se cae, lo recogido desde el último guardado se pierde (la copia local del invitado no cuenta, a propósito).
- Mientras está unido, el invitado descarta sus propias escrituras locales del personaje y solo acepta las copias del anfitrión.
- Si se pierde el anfitrión, el invitado hace «Guardar y salir».

## Fallos de la prueba Odin ↔ Thor (diciembre 2026)

### A — la Odin tarda en salir como anfitrión o aparece y desaparece en la Thor

Medido en la Odin: el ahorro de energía de la wifi ya está **apagado** (`iw dev wlp1s0 get power_save` → `off`; ArmadaOS trae
`wifi.powersave=2` de Valve en `/etc/NetworkManager/conf.d/99-valve-wifi-backend.conf`), y solo hay una interfaz (`wlp1s0`). El
primer anuncio sale **1,8 s** después de arrancar el proceso del juego (`[netbridge] anuncio: primer envío …` en `boot.log`), así que
tampoco es el arranque. Lo que queda es que la Thor (Android) pierde datagramas de difusión, que es lo habitual en Android aunque se
tenga el `MulticastLock`, y que con la caducidad de 4 s bastaban cuatro anuncios perdidos para que la partida parpadeara.
Arreglo: **pregunta y respuesta** (`VXIN?` → respuesta unicast, ver arriba) y caducidad de **10 s**. El anfitrión de Linux ya
contesta; **para que la Thor deje de perder la partida, el launcher de Android tiene que mandar `VXIN?` cada segundo** y subir la
caducidad a 10 s.

### B — el invitado se queda pegado al anfitrión y le cuesta moverse

Probado con las dos copias en la misma Odin (`DM_NET_JOIN=127.0.0.1:4000`), con y sin latencia simulada (`DM_NET_TEST_DELAY_MS`):

- **No es la red.** Ping 0,1–0,5 ms en local; la cola se vacía entera en cada vuelta (como mucho 1–4 marcos por vuelta jugando,
  ~20 al entrar); los mensajes van ya en un solo paquete.
- **No es una confusión de identidades.** Cada jugador tiene sus ids (`0x59` del anfitrión 1–7, del invitado 8–0x0e: el juego manda
  siete por jugador, también en partida normal) y el servidor aplica el movimiento del invitado a su propia unidad (`0x0f` con id 8).
- **Es la colisión entre jugadores.** El servidor coloca al invitado en el punto de llegada del pueblo; si el anfitrión sigue ahí
  (lo normal al empezar), lo pone en diagonal pegado a él (anfitrión (141d,13b9), invitado (141c,13b8)). Desde esa posición el
  servidor **no mueve la unidad del invitado durante ~3,5 s** aunque su cliente sí la mueva en pantalla y mande su posición (`0x42`,
  ~10/s) y órdenes de correr (`0x03`); pasado ese tiempo la recoloca de golpe donde dice el cliente (`0x15` con el último byte a 0) y ya
  la sigue. Si el anfitrión se ha apartado antes, el servidor mueve al invitado a los 0,2–0,3 s. Además los jugadores chocan entre
  sí: andando hacia el anfitrión, el invitado se queda corriendo contra él (también en su propia pantalla). Con latencia, cliente y
  servidor no ven al anfitrión en el mismo sitio y el servidor recoloca al invitado junto a él: de ahí el «pegado».
- Probado y descartado: convertir cada `0x42` del invitado en un `0x03` en el anfitrión. El servidor ya recibe los `0x03` del cliente
  y no los aplica mientras está bloqueado; con la conversión había más recolocaciones (5 frente a 2), así que se quitó.

Medidas del registro (`DM_NETPROBE`): servidor→invitado `0x15` = recolocar {tipo, id u32, x u16, y u16, forzar u8}; servidor→anfitrión
`0x0f` = un jugador se mueve {tipo, id u32, modo, destino x/y, ?, actual x/y}; invitado→servidor `0x42` = posición con stick {u8 0x42,
u16 ?, x, y}, `0x03` = correr hasta {x, y, x, y, ceros hasta 210 bytes}, `0x6f` = milisegundos de juego del cliente.
Mientras no esté el arreglo: **que el anfitrión se aparte unos pasos del punto de llegada antes de que entre el invitado**, y no
caminar el uno contra el otro.
Siguiente paso: localizar en el servidor del juego la colisión entre unidades de jugador (o la elección del punto de llegada) para
quitarla con los clientes remotos; tocará `dm/host` y, por tanto, también el APK.

## Pendiente

Probar entre dos dispositivos reales; Android (permiso INTERNET, pantalla propia, relay para CGNAT);
dejar de ejecutar la partida local «fantasma» del invitado.
