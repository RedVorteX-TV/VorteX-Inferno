# Multijugador (VorteX Inferno) — experimental

Puente de red propio en `dm/host/dm_netprobe.c`. El juego de Switch no trae TCP/IP utilizable, así que el port conecta
el servidor de partida que ya corre dentro del juego del anfitrión con el cliente del invitado.

## Uso (lanzador de Linux)

El lanzador tiene dos pestañas: **Juego** (las opciones de siempre) y **Multijugador**. Se cambia con **R1 / L1** (RB / LB con iconos
de Xbox, R / L con los de Switch; sigue la opción «Iconos de botones»), con **Tab** / Mayús+Tab en el teclado o tocando la pestaña.
Lo elegido en una pestaña se conserva al pasar a la otra. Con el multijugador activo, la pestaña lleva un punto dorado.
(La tecla para mover la instalación, que antes era Tab, pasa a ser **F2**; en el mando sigue siendo Select.)

**Modo** (no se recuerda: siempre empieza en «Jugar solo»):
- **Crear partida**: el juego escucha en TCP 4000 y anuncia la partida en la red local (UDP 4001). La ayuda muestra tu IP local.
  - **Nombre de la partida** (hasta 24 caracteres; teclado en pantalla). Vacío: los demás ven «Partida de <personaje>».
  - **Nivel mínimo del personaje** (sin mínimo, 2, 5, 10 … 99). Lo comprueba el anfitrión con el `.d2s` que sube el invitado.
  - **Máximo de jugadores**: de **2 a 8** contándose a sí mismo (hasta 7 invitados a la vez, desde la 1.2.0); **4 por defecto**. Más de 4 puede ir lento si el equipo del anfitrión no es potente; el anuncio lleva `jugadores|máximo`.
  - **Contraseña** (opcional) y **Recordar la contraseña** (por defecto no; si sí, va a `launcher.cfg` como `net_pass=`).
  - Se recuerdan en `launcher.cfg`: `net_name=`, `net_minlvl=`, `net_max=`, `net_keeppass=`.
- **Unirse a una partida**: la lista de la red local aparece en la misma pestaña y se actualiza sola.
  - **Dificultad**: Todas (por defecto) / Normal / Pesadilla / Infierno. Las partidas cuyo anfitrión aún no ha entrado («eligiendo…»)
    pasan siempre el filtro. No se recuerda.
  - **Buscar por nombre**: teclado en pantalla; filtra mientras se escribe (sin mayúsculas ni tildes) por nombre de partida o de personaje.
  - Cada fila: nombre, dificultad, `jugadores/máximo`, `nivel N+` y un candado si tiene contraseña. En gris: otra versión, llena o
    anfitrión aún fuera de partida.
  - **A** sobre una partida: si tiene candado se pide la contraseña; luego el lanzador **comprueba con el anfitrión** (conexión corta con
    el mismo saludo que el juego) y solo arranca el juego si vale. Un rechazo (contraseña, versión…) se enseña ahí mismo. Si el anfitrión
    no responde (su juego aún carga), se puede unir igualmente: el juego reintenta 10 minutos.
  - **Dirección manual** (editor con la cruceta; se recuerda como `net_addr=`). Sirve para Tailscale/VPN.
  - **Por Internet, sin servidores:** «Abrir a Internet» al crear y «Código de partida» al unirse. Ver `docs/ONLINE.md`
    (todo en `dm/host/dm_online.h`; borrarlo quita el online).
- **Teclado en pantalla**: cruceta/stick para moverse, A tecla, B borrar, X mayúsculas, Y espacio, Start aceptar, Select cancelar;
  también táctil y teclado físico (Enter acepta, Esc cancela). Sin `|` ni caracteres de control (van en el anuncio).

### Variables `DM_NET_*` (todo lo que el juego necesita entra por aquí; Android las pasa igual)

| Variable | Quién | Qué |
|---|---|---|
| `DM_NET_HOST=<puerto>` | anfitrión | crear partida (4000) |
| `DM_NET_NAME=<texto>` | anfitrión | nombre de la partida (UTF-8; se limpia: sin `\|` ni controles, máx. 24 caracteres). Vacía = sin nombre |
| `DM_NET_MINLVL=<0-99>` | anfitrión | nivel mínimo (0 = ninguno) |
| `DM_NET_MAX=<n>` | anfitrión | máximo de jugadores contándose a sí mismo; se limita a 2..`DM_NET_MAX_PLAYERS` (8); sin ella, `DM_NET_DEFAULT_PLAYERS` (4) |
| `DM_NET_PASS=<texto>` | los dos | anfitrión: contraseña de su partida (vacía = sin contraseña). Invitado: la que escribió el jugador |
| `DM_NET_JOIN=<ip:puerto>` | invitado | unirse |
| `DM_NET_ANNOUNCE=0` | anfitrión | no anunciar en la red local |
| `DM_NETPROBE=<archivo>` | los dos | registro de tráfico (pruebas) |
| `DM_NET_POSSYNC=0` | los dos | quitar la sincronía de posición del invitado (en el invitado no manda `Q`; en el anfitrión no corrige) |
| `DM_NET_STOPFIX=0` | anfitrión | quitar el arreglo de la parada con el stick (`nb_guest_stop`) |
| `DM_NET_DBG=1` | los dos | cada 200 ms, en el registro, la posición (con fracción) y el destino de cada jugador en el cliente propio y, en el anfitrión, en su servidor, con `t=` del reloj monótono; en el anfitrión, además, el contador de jugadores de la partida al entrar y salir el invitado (`jugadores:`) |
| `DM_NET_TEST_DELAY_MS=<ms>[:<var>]` | los dos | prueba: retrasa lo recibido (latencia simulada, en orden) |
| `DM_NET_WATCHDOG=0` | los dos | quitar el vigilante del bucle del juego (ver «Cierre desde el modo Gaming») |
| `DM_NET_TEST_FREEZE_AT=<s>` | los dos | prueba: a los `<s>` s de conectar, el bucle del juego se para 12 s |
| `DM_NET_TEST_SOCKBUF=<bytes>` | los dos | prueba: búferes del socket pequeños (para llenarlos enseguida) |

Requisitos: misma versión del juego (`GAME_BUILD_ID`), del protocolo del puente (`DM_NET_PROTO`) y de **VorteX Inferno**
(`DM_VORTEX_VERSION`). Hasta 7 invitados a la vez (`DM_NET_MAX_PLAYERS` = 8, por defecto `DM_NET_DEFAULT_PLAYERS` = 4, en `dm/host/dm_netproto.h`; ver «Varios invitados»).

### Versión de VorteX Inferno

Está en `dm/host/dm_vortex_version.h`, un único archivo que compilan Linux y Android: las dos plataformas tienen
**la misma** versión y pueden jugar juntas si coincide. El anfitrión rechaza a un invitado con otra versión
(«versión de VorteX Inferno distinta (anfitrión X, invitado Y)») y el lanzador marca esas partidas como «otra versión» y no deja
unirse. **Hay que subirla en cada cambio que se publique** (y al traer cambios del port original), para que nunca se
mezclen copias con reglas, objetos o arreglos distintos. No es la versión del paquete de Linux (`dm/linux/PORT_VERSION`)
ni el `versionName` de Android, que son de cada plataforma.
Personajes de Elysium y normales no se mezclan (el anfitrión lo rechaza).

## Protocolo (v4)

TCP, tramas `u32 LE longitud + bytes` (máx. 0x10000). Primer byte de control:

| Trama | Sentido | Contenido |
|---|---|---|
Todas las tramas de control empiezan por `0xff` y una letra; los desplazamientos (@) cuentan desde el `0xff`.

| Trama | Sentido | Contenido |
|---|---|---|
| `H` | invitado → anfitrión | u8 proto @2, build[40] @3, versión Vortex[32] @43, plataforma[16] @75 (91 bytes) |
| `W` | anfitrión → invitado | u8 proto @2, en_partida @3, elysium @4, nombre[16] @5, u32 LE semilla del mapa @21 (0 = no se sabe), **reto[16] @25, con_contraseña @41, nivel_mínimo @42** (43 bytes; v4) |
| `K` | invitado → anfitrión | **v4**: HMAC-SHA256(clave = contraseña UTF-8, mensaje = los 16 bytes del reto) @2 (34 bytes). Solo si `W` dice con contraseña |
| `k` | anfitrión → invitado | **v4**: contraseña correcta (sin datos) |
| `J` | invitado → anfitrión | u8 elysium @2, nombre[16] @3, **u8 nivel @19** (20 bytes; el nivel es `.d2s +0x1b`) |
| `A` / `X`+motivo | anfitrión → invitado | aceptado / rechazado (motivo con código, ver abajo) |
| `0xff 'S'`+d2s | anfitrión → invitado | copia del personaje del invitado (el anfitrión es la autoridad) |
| `0xff 'R'` | invitado → anfitrión | pide la posición del jugador del anfitrión; respuesta: un `0x15` normal |
| `0xff 'Q'` | invitado → anfitrión | dónde está el invitado, cada 150 ms ya dentro: u32 LE id de su unidad @2, u16 LE x @6, u16 LE y @8, u8 moviéndose @10 (11 bytes). Ver «Sincronía de posición». Un anfitrión que no lo conoce lo ignora (no cambia `DM_NET_PROTO`) |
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

**Contraseña (v4).** Nunca viaja: el anfitrión manda un reto aleatorio de 16 bytes (`/dev/urandom`) en cada `W` y el invitado
contesta `K` con el HMAC-SHA256 del reto con la contraseña como clave; el anfitrión compara en tiempo constante. Hasta que `K` vale,
`J` se rechaza. **Fallos seguidos desde la misma IP:** al 3.º, espera de 5 s; luego 10, 20, 40 y 60 s (motivo 9, también al conectar);
un acierto pone la cuenta a cero. El lanzador usa el mismo saludo (`H` → `W` → `K` → `k`/`X`) en una conexión corta para comprobar la
contraseña antes de arrancar el juego; el anfitrión la trata como una conexión más.

**Nivel mínimo (v4).** `J` trae el nivel, pero manda el anfitrión: si hay nivel mínimo, tras aceptar **retiene** todo lo del invitado
(sin meterlo en su servidor) hasta ver el primer trozo de su personaje (`0x6c`, `.d2s +0x1b`). Si no llega, se rechaza y el servidor
no se entera de nada; si no llega en 15 s, motivo 14.

**Motivos de rechazo (v4).** `X` lleva `#<código>|<a>|<b>` y cada lado lo traduce (es/en; tablas en `dm/host/dm_netproto.h`).
Un `X` sin `#` es texto libre (versiones anteriores) y se enseña tal cual.

| Código | es | en |
|---|---|---|
| 1 | versión del multijugador distinta (anfitrión a, tú b): actualizad los dos a la misma versión | different multiplayer version (host a, you b): update both to the same version |
| 2 | versión del juego distinta: hace falta la misma actualización del juego en los dos | different game version: both need the same game update |
| 3 | versión de VorteX Inferno distinta (anfitrión a, tú b): actualizad los dos a la misma versión | different VorteX Inferno version (host a, you b): update both to the same version |
| 4 | el anfitrión todavía no está en una partida | the host is not in a game yet |
| 5 | tu personaje es de Elysium y la partida del anfitrión es normal: no se pueden mezclar | your character is Elysium and the host's game is normal: they can't be mixed |
| 6 | tu personaje es normal y la partida del anfitrión es de Elysium: no se pueden mezclar | your character is normal and the host's game is Elysium: they can't be mixed |
| 7 | la partida está llena | the game is full |
| 8 | contraseña incorrecta | wrong password |
| 9 | demasiados intentos fallidos; espera a s y vuelve a probar | too many failed attempts; wait a s and try again |
| 10 | tu personaje es nivel a; esta partida pide nivel b o más | your character is level a; this game requires level b or higher |
| 11 | falta el saludo | missing greeting |
| 12 | se perdió la conexión con el anfitrión (lo genera el invitado) | the connection to the host was lost |
| 13 | el personaje entró antes de recibir el mapa del anfitrión; sal y vuelve a entrar en la partida (lo genera el invitado) | the character entered before the host's map arrived; leave and enter the game again |
| 14 | el anfitrión no recibió tu personaje | the host did not receive your character |

En el juego del invitado salen como «Multijugador: <motivo>. Sigues jugando solo.» / «Multiplayer: <reason>. You keep playing alone.»
(o «… se perdió la conexión con el anfitrión. Guardando y saliendo.» / «… the connection to the host was lost. Saving and leaving.»),
según el idioma del juego (español de España o de Latinoamérica → español; el resto → inglés).

**Dificultad.** El anfitrión la saca del paquete «flags de la partida» que su servidor manda a su propio cliente al entrar
(S2C `0x01`, 8 bytes: `01 dificultad u32 u8 u8`, como en el juego clásico; 0 normal, 1 pesadilla, 2 infierno). Comprobado con
Normal; Pesadilla e Infierno siguen el mismo formato, pero no se han podido probar (los personajes de prueba no las tienen).

El resto son paquetes del juego tal cual (C2S hacia el anfitrión, S2C hacia el invitado). Cada trama sale con **una sola**
llamada (`sendmsg` con cabecera y datos; antes eran dos `send()`, y con `TCP_NODELAY` cada mensaje salía en dos paquetes).

### Encontrar partidas en la red local (UDP 4001)

**Anuncio** (anfitrión, cada segundo): a 255.255.255.255:4001, a la difusión de **cada** interfaz IPv4 activa (`getifaddrs`) y a
127.0.0.1:4001. Texto ASCII sin fin de línea:
`VXIN|proto|puerto|en_partida|elysium|lleno|personaje|plataforma|versión|nombre_partida|dificultad|nivel_mín|jugadores|máximo|contraseña`
(el personaje y el nombre pueden ir vacíos). Los campos 10-15 son de la v4: dificultad `-1` = aún eligiendo (fuera de partida), 0/1/2;
nivel mínimo 0 = ninguno; `jugadores` = 0 fuera de partida, 1 + invitados dentro; `lleno` = 1 si ya hay máximo − 1 invitados conectados o se
llegó al máximo; contraseña `0`/`1` (nunca la contraseña). Ejemplo: `VXIN|4|4000|1|0|0|Lucia|linux|1.1.1|Sala de Lucía|0|10|1|2|1`.
Ocupa como mucho ~200 bytes: el que escucha debe leer al menos 400. Un lanzador de antes ignora los campos de más.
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

**Sincronía de posición (`DM_NET_POSSYNC`, activa por defecto; 3 dic).** Medido con `DM_NET_DBG=1` en dos copias en la misma Odin (las
líneas `pos:` de los dos registros llevan el mismo reloj): el invitado corre con el stick 1,5 s, para, corre otra vez y para.

| Latencia simulada | Mientras anda (copia del servidor ↔ invitado) | Tras pararse, sin sincronía | Tras pararse, con sincronía |
|---|---|---|---|
| 0 | ≤ 2 casillas | ≤ 0,7 (mismo punto) | igual |
| 120 ± 60 ms | ~4,4 (es la latencia) | ≤ 0,7 casi siempre | ≤ 0,36 (en una prueba corrigió una vez una copia que seguía) |
| 350 ± 150 ms | 8–13 | a veces la copia **sigue ~10 casillas** y se queda allí (y el servidor llega a devolver al invitado hacia ella) | ≤ 0,9 |
| 0, sin el arreglo de la parada (`DM_NET_STOPFIX=0`) | — | **9,9** siempre | **0,36**: corrige a 3 casillas y vuelve |

Cómo funciona: el invitado manda `0xff 'Q'` cada 150 ms (~100 bytes/s). La parada (`0x03` con origen = destino) o dos avisos `Q`
seguidos de «quieto» dejan **armado** el punto del invitado, y el anfitrión lo vigila **en cada vuelta del bucle** (`nb_ps_enforce`):
- si la copia corre hacia otro sitio, se le pone como destino el punto del invitado (el servidor vuelve a alargar el destino del stick
  ~0,1 s después de la parada; antes la copia se pasaba 3 casillas y volvía, o se quedaba lejos);
- si la copia **ya está parada** a más de 1 casilla, el anfitrión inyecta en nombre del invitado un `0x42` (paso de stick) hacia el punto,
  que la pone en marcha, y la vuelta siguiente le pone el destino. `0x42` = `s16 ángulo` (1/1024 de vuelta; la dirección de avance es
  ángulo + 180°: `0xfd80` → (+1,−1), `0xfe7f` → (+1,+1), `0xff80` → (−1,+1)), `u16 x`, `u16 y` (su casilla actual). Como mucho 6 por parada;
- se desarma cuando el invitado vuelve a andar (`0x42`, `0x03` hacia otro punto, `Q` en otra casilla). El primer `Q` después de parar
  aún dice «moviéndose» y no desarma si es la misma casilla; un `Q` «quieto» en los 0,3 s siguientes a un `0x42` no arma.
En el registro: `sincronía: la copia iba hacia … la llevo allí` y `sincronía: copia parada en …: la pongo en marcha hacia él`.

Medido otra vez (3 dic, segunda versión; dos copias en la Odin, el invitado corre 1,5 s, para, corre y para):

| Latencia simulada | Antes, tras parar | Ahora, tras parar |
|---|---|---|
| 0 | a veces se pasa 3 casillas y vuelve; una vez quedó parada a 3,3 para siempre | misma casilla (≤ 0,7, es la fracción de casilla) |
| 120 ± 60 ms | ≤ 0,7 casi siempre | misma casilla |
| 350 ± 150 ms | ≤ 0,9 tras corregir | misma casilla, sin pasarse |
| 0, `DM_NET_STOPFIX=0` (fuerza la copia parada lejos) | parada a 3,3 casillas para siempre | «la pongo en marcha» → acaba en su casilla |

Mientras corre, la copia va detrás lo que tarda la red (≤ 2 casillas sin latencia, ~4 con 120 ms): eso no se puede quitar sin adivinar.

**Número de jugadores (dificultad).** El invitado cuenta como jugador de verdad en la partida del anfitrión: el contador de clientes de
la partida del servidor (`G+0x140`, el mismo que baja la función del juego que saca a un jugador, `main+0x5dc570`, y que se compara con
el máximo de 8 en `main+0x6443b0`) pasa de 1 a 2 al entrar el invitado y vuelve a 1 al salir (medido con `DM_NET_DBG=1`: línea
`jugadores: en G sube al entrar y vuelve al salir: +0x140:1→2→1`). Es el número de jugadores del que salen la vida de los monstruos y la
experiencia, como en una partida de 2 jugadores del juego original.

**Al revés** (el anfitrión anda y el invitado lo mira), con 350 ± 150 ms: mientras anda va unas 3–9 casillas por detrás (la latencia) y al
pararse queda a ≤ 1,4 casillas por eje. No hace falta corregir; si alguna vez hiciera falta, el invitado ya puede pedir la posición del
anfitrión con `0xff 'R'` (respuesta `0x15`, que recoloca la unidad en su cliente).

Antes de entrar no cambia nada: si el anfitrión rechaza al invitado, este sigue jugando solo en su partida local, como hasta ahora.

Sigue pasando, como en el juego original, que dos jugadores no pueden ocupar la misma casilla: al aparecer juntos se separan un paso.

### C — al cerrar el juego desde el modo Gaming siendo anfitrión se queda colgado (3 dic)

**Lo que dicen los registros del caso de Adrian** (`boot.log` de la instalación, diario de `systemd`, `~/.local/share/Steam/logs`):
- La partida de anfitrión con la Thor de invitado (15:45 – 15:49). A las 15:48:23 se abre el menú de Steam y a las 15:48:29 se vuelve al
  juego. **Desde ese momento el bucle del juego ya no avanza**: la línea `red:` que se escribe cada 5 s desde el bucle deja de salir, pero
  el hilo del servidor sigue vivo, y no hay corte de conexión.
- **Steam no le mandó nada al juego** hasta que Adrian mantuvo pulsado el botón de encendido (15:49:05) y la Odin empezó a reiniciarse:
  entonces llegó el `SIGTERM` (15:49:11), el juego salió ordenadamente en 0,03 s y, al deshacerse el montaje de la AppImage, un hilo cayó
  con `SIGBUS` (volcado de memoria). La cadena de procesos es la normal (`armada-game-launch` → `steam-launch-wrapper` → `reaper` →
  AppImage → juego): no hay ningún huérfano.

**Lo que se comprobó aquí** (script de prueba con dos copias en la Odin, `SIGTERM` al juego como hace Steam): anfitrión con invitado
en partida, y anfitrión que hace «Guardar y salir» con el invitado aún conectado: **sale en 0,6 s** en los dos casos. Los hilos del puente
(`accept`, `recv`, anuncio UDP) no impiden salir porque la salida es `_exit`. No se pudo reproducir el bloqueo (ni en el escritorio ni en
gamescope anidado).

**Cambios** (no cambian el protocolo):
1. **Envío con tope.** `nb_send` bloqueaba sin límite si el otro lado dejaba de leer (app de Android en segundo plano, wifi caída sin
   aviso). Se llama desde el bucle del juego (ping), desde el servidor (paquetes para el invitado) y desde el hilo que recibe, así que podía
   dejar el juego parado. Ahora: `SO_SNDTIMEO` de 2 s y **10 s en total por mensaje**; pasado eso se corta («el otro lado no lee desde hace
  10 s; corto») como cualquier pérdida de conexión (el anfitrión guarda y saca al invitado). Al cortar se hace `shutdown()`, que despierta
  al hilo que recibe (antes `close()` lo dejaba esperando en `recv()`).
2. **Par muerto.** `SO_KEEPALIVE` (10 s + 4 × 5 s) y `TCP_USER_TIMEOUT` 30 s: un invitado que desaparece sin cerrar ya no deja la partida
   «llena» para siempre.
3. **Vigilante** (`DM_NET_WATCHDOG=0` lo quita): si el bucle del juego no avanza en 10 s con el multijugador activo, escribe en `boot.log`
   en qué está cada hilo (estado y `wchan`: `D` = esperando al núcleo o a la GPU, `futex` = un cerrojo, `sk_stream_wait_memory` = un
   envío) y, cuando vuelve a avanzar, cuánto estuvo parado. Probado con `DM_NET_TEST_FREEZE_AT`.
4. **Salida sin volcado.** Al empezar la salida ordenada, el proceso ya no escribe volcado de memoria y un `SIGBUS` tardío (el montaje de la
   AppImage desaparece porque Steam también cierra su runtime) termina con `_exit(0)` en vez de como un fallo.

Salir **guardando** no cambia: «Guardar y salir» guarda como siempre (también al invitado); el `SIGTERM` no guarda, igual que antes.

**Si vuelve a pasar:** antes de reiniciar, desde el modo escritorio o por SSH:
`ps -eLo pid,tid,stat,wchan:32,comm | grep -i vortex`, `ss -tnp | grep vortex` y `cat /proc/<pid>/stack`. Y guardar el `boot.log`:
con el vigilante, las líneas `vigilante:` dicen en qué se quedó cada hilo. Para cerrarlo sin reiniciar: `kill -9 <pid del juego>`.

## Varios invitados (1.2.0)

El anfitrión admite hasta `DM_NET_MAX − 1` invitados a la vez: de 2 a 8 jugadores como el juego (`DM_NET_MAX_PLAYERS` = 8), **4 por
defecto** (`DM_NET_DEFAULT_PLAYERS`). Con más de 4, el equipo del anfitrión mueve el servidor de todos (jugadores en zonas distintas a la
vez) además de su propia partida, y su subida manda a cada invitado todo lo de la partida (medido en el campamento: ~17 KB por invitado y
minuto; en combate bastante más, del orden de decenas de KB/s): el launcher avisa de que puede ir lento si el equipo no es potente. Todo lo que ya había para un invitado va ahora **por invitado**,
en una ficha (`nb_peer` en `dm_netprobe.c`): socket y su cerrojo de envío, saludo, reto y contraseña, nivel mínimo (con su propia retención
hasta ver el `.d2s`), nombre del personaje, id de cliente del juego, id de su unidad, autoguardado al recoger y sincronía de posición.
El lado del invitado no cambia (sigue teniendo una sola conexión, con el anfitrión).

- **Plazas.** El hilo que acepta ocupa una plaza libre y le da un **nº de cliente de transporte nuevo** (nunca se repite: también uno nuevo
  en cada entrada a la partida por la misma conexión). Al cerrarse la conexión, el hilo que recibe deja en la cola `0xff 'L'` (si estaba
  dentro: el servidor lo guarda y lo saca, como antes) y `0xff 'Z'`; el hilo principal suelta la plaza al procesar `'Z'`, que es lo último de
  esa conexión. Los marcos internos llevan una marca (`internal`): un `'L'` / `'Z'` que llegue por la red no hace nada.
- **Cada `.d2s` a su dueño.** El servidor serializa a todos (`0x5dd1d0(id, …)`); el anfitrión manda la copia (`0xff 'S'`) al invitado
  cuyo personaje tiene **ese nombre** (+0x12b), nunca por posición. El id de cliente del juego de cada invitado sale de ahí; para los trozos
  que no son `.d2s` se usa la regla de antes (el primer id es el anfitrión, uno nuevo es del único invitado aceptado que aún no tiene id).
- **Nombres repetidos.** Dos personajes con el mismo nombre no pueden estar en la misma partida: el anfitrión rechaza la entrada
  (`#15`, «ya hay un personaje llamado X en la partida»).
- **Paquetes del servidor.** Lo que el servidor manda a un cliente de transporte sale por el socket de ese invitado. Los invitados se ven
  entre ellos sin nada más: el servidor les manda las altas (`0x59`) de los demás como en una partida en red del juego.
- **Registro:** «invitado conectado (cliente de transporte N, plaza P, k de máx invitados)», «plaza libre», y «jugadores en la partida: N»
  cada vez que cambia el contador del servidor (`G+0x140`).

**Probado en la Odin** (`~/d2r-vtest/quad.sh`: anfitriona Lucia + Kiara, Mira, Nadia; cada copia del juego en esta máquina usa ~1,6 GB y
caben **3 a la vez**; con 4 la GPU se queda sin memoria, cosa de la prueba en un solo equipo): 3 jugadores dentro a la vez, contador del
servidor 1→2→3→2→1; cada invitada recibe solo su `.d2s` y lo confirma; autoguardado al recoger por invitada; Kiara recibe el alta de Mira y
Mira la de Kiara; una plaza liberada la ocupa la siguiente con un cliente de transporte nuevo (Nadia en la plaza de Kiara); con
`DM_NET_MAX=2` la segunda invitada recibe «la partida está llena» y sigue sola. El cuarto jugador usa el mismo código (plaza 2) pero no se
pudo meter dentro en un solo equipo.

## Pendiente

Probar entre dos dispositivos reales; Android (permiso INTERNET, pantalla propia, relay para CGNAT);
dejar de ejecutar la partida local «fantasma» del invitado.
