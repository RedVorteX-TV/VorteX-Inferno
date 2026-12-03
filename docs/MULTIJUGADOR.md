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

## Protocolo (v3)

TCP, tramas `u32 LE longitud + bytes` (máx. 0x10000). Primer byte de control:

| Trama | Sentido | Contenido |
|---|---|---|
| `H` | invitado → anfitrión | u8 proto, build[40] @3, versión Vortex[32] @43, plataforma[16] @75 |
| `W` | anfitrión → invitado | u8 proto, en_partida, elysium, nombre[16], u32 LE semilla del mapa @21 (0 = no se sabe; desde v3) |
| `J` | invitado → anfitrión | u8 elysium, nombre[16] (cuando ya conoce su personaje) |
| `A` / `X`+motivo | anfitrión → invitado | aceptado / rechazado |
| `0xff 'S'`+d2s | anfitrión → invitado | copia del personaje del invitado (el anfitrión es la autoridad) |
| `0xff 'R'` | invitado → anfitrión | pide la posición del jugador del anfitrión; respuesta: un `0x15` normal |
| `0xff 'P'` | los dos sentidos | ping: u8 respuesta (0 pregunta, 1 respuesta), u64 LE marca de tiempo en ns del que pregunta. Se contesta al momento desde el hilo de recepción (sin pasar por la cola del juego) devolviendo la misma marca con respuesta = 1. Cada lado manda uno por segundo y registra cada 5 s `[netbridge] red: ping mín/media/máx` y el estado de la cola. Un lado que no lo conozca lo ignora (no hace falta subir `DM_NET_PROTO`). |

**Semilla del mapa (v3).** El mapa de una partida sale de la semilla del personaje que la crea (`.d2s` +0x9b; el `.map` no
cuenta). El invitado tiene su propia partida local y su cliente usa las salas de esa partida: si su semilla no es la del anfitrión,
el campamento del Acto 1 queda en otro sitio y el primer paquete del anfitrión que nombra una sala (0x07) no la encuentra → cierre
en `main+0x52e698` (visto con un personaje nuevo en Android; en Linux no salía porque los personajes de prueba compartían semilla).
Por eso el anfitrión apunta su semilla al subir su personaje (`0x6c`, primer trozo; el alijo compartido también empieza por
`55aa55aa`, pero detrás lleva el tipo 2 en vez de la versión 0x69) y la manda en `W`. El invitado retiene la subida entera de su
personaje (trozos de 255 bytes, tamaño en +8), cambia la semilla y **rehace la suma de control** (+0x0c; sin ella el servidor da error
fatal al entrar), y la entrega en el mismo orden a su servidor local y al anfitrión (`[netbridge] invitado: mi partida local usa el
mapa del anfitrión, semilla X → Y`). Consecuencias: el personaje del invitado vuelve con la semilla del anfitrión (su mapa pasa a ser
ese), y el anfitrión ya no se queda con la semilla del invitado (antes el servidor adoptaba la del último que entraba y guardaba con
ella al personaje del anfitrión). Si la subida pasó antes de la bienvenida y la semilla no coincide, el invitado no pide unirse:
sigue en solitario con un aviso («sal y vuelve a entrar»).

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

### B — el invitado ve al anfitrión encima de él y le cuesta moverse

**Causa: la partida local del invitado.** El invitado sigue teniendo su propia partida local, de la que sale su cliente, y en ella su
personaje es la unidad de jugador **1**, el mismo id que el anfitrión en la suya. En partida local el cliente no usa paquetes para las
unidades que existen en su servidor local: las copia de él. Así, en el cliente del invitado, la unidad 1, que en la partida de verdad
es el anfitrión, era una copia del propio invitado:
- el anfitrión aparecía en el punto de llegada (donde había aparecido el invitado) y no donde estaba;
- seguía al invitado paso a paso, porque las órdenes del invitado también entraban en su servidor local;
- no hacía caso de nada de lo que mandaba el anfitrión (`0x24` con el stick, `0x0f` al correr, ni siquiera la recolocación `0x15`).

Además, la colisión con esa copia era lo que bloqueaba al invitado unos segundos al entrar. Medido con `DM_NET_DBG=1`, que cada segundo
escribe en `boot.log` las unidades de jugador del servidor y del cliente: la posición de la unidad 1 del cliente del invitado coincidía,
coordenada a coordenada, con la de la unidad 1 de su servidor local.

**Arreglo (`dm/host/dm_netprobe.c`):**
1. Cuando el anfitrión acepta al invitado, las órdenes de su cliente se mandan al anfitrión y ya **no** entran en su servidor local
   (`nb_on_c2s`).
2. Dos segundos después, el jugador del invitado **sale de su partida local** con la misma orden que usa el juego para irse (`0x69`,
   inyectada por el puente) (`nb_ghost_leave`).
3. Acto seguido, el invitado pide al anfitrión su posición con el marco nuevo **`0xff 'R'`**. El anfitrión contesta con un `0x15` con
   la posición actual de su jugador, porque lo que llegó antes no se aplicó (`nb_send_my_pos`).

`DM_NET_GHOST=0` vuelve al comportamiento anterior, solo para comparar.

**Parada con el stick (`nb_guest_stop`).** Con el stick, el servidor lleva la unidad hacia un destino adelantado unas 10 casillas
(ruta `+0x10`, con copia en `+0xc8`), que el cliente renueva a cada paso con `0x42`. Al jugador local del anfitrión lo para porque lee
su stick directamente. El invitado, al soltar el stick, solo manda un `0x03` «ve a donde estoy», que el servidor no aplica porque su
unidad ya está ahí. Por eso seguía corriendo 1,3 s y el anfitrión lo veía 10 casillas más allá de donde el invitado se había parado.
Ahora, cuando llega esa parada, el puente pone como destino el punto donde se paró el invitado. `DM_NET_STOPFIX=0` lo quita.

**Comprobado en la misma Odin** (dos copias, `DM_NET_JOIN=127.0.0.1:4000`), sin latencia y con 120 ± 60 ms simulados
(`DM_NET_TEST_DELAY_MS`):
- el anfitrión se aparta, entra el invitado y anda: el invitado ve al anfitrión donde está, y el anfitrión ve al invitado moverse
  desde el primer momento, sin el bloqueo de 3,5 s;
- al pararse, los dos ven al invitado en el mismo punto;
- el anfitrión anda y el invitado lo ve hacer el mismo recorrido;
- el invitado sale con «Guardar y salir», y el anfitrión lo guarda y le manda su `.d2s`.

Antes de entrar no cambia nada: si el anfitrión rechaza al invitado, este sigue jugando solo en su partida local, como hasta ahora.

Sigue pasando, como en el juego original, que dos jugadores no pueden ocupar la misma casilla: al aparecer juntos se separan un paso.

## Pendiente

Probar entre dos dispositivos reales; Android (permiso INTERNET, pantalla propia, relay para CGNAT);
dejar de ejecutar la partida local «fantasma» del invitado.
