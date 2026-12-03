# Online por Internet (propuesta, sin implementar)

Hoy las partidas solo se ven en la red local (anuncio UDP `VXIN`, ver `MULTIJUGADOR.md`) o con IP a mano por VPN (Tailscale).
Objetivo: **una lista de partidas por Internet** y **unirse sin VPN ni tocar el router**, como Ryujinx (LDN con servidor público) o
Eden (salas con lista pública). Este documento compara opciones y propone un plan; no cambia nada del código todavía.

## 1. Cómo lo hacen Ryujinx y Eden (comprobado en su código, diciembre 2026)

### Ryujinx — servidor LDN (`github.com/Ryubing/LdnServer`, MIT, C# / .NET)
- El README lo define como servidor de *matchmaking* para la red inalámbrica local emulada: los jugadores crean «redes» en el
  servidor y los demás las encuentran como si estuvieran cerca. Escucha en **TCP 30456** (`LDN_PORT`); usa **Redis** para las
  estadísticas (partidas públicas/privadas, jugadores) y la librería `NetCoreServer`.
- **El tráfico de la partida:** «By default, Ryujinx attempts to create a proxy server on the network owner's system, expose a port
  to the internet, and tell joiners to connect to it. If this does not work, the proxy is done through the master server itself».
  Es decir: primero **directo al anfitrión** (abre el puerto con **UPnP**; el protocolo tiene `ExternalProxy`, `ExternalProxyToken`
  —un token de 16 bytes que el servidor entrega para autenticar a quien llega— y `ExternalProxyState`), y si falla, **relé por el
  servidor central** (`master_proxy_count` en sus estadísticas).
- **Privadas:** con *passphrase* (`PassphraseMessage`, 128 bytes): una partida es pública si no tiene. La passphrase separa grupos;
  viaja al servidor (no es un reto y respuesta como el nuestro).
- El servidor es solo para Ryujinx («Ryujinx-to-Ryujinx gameplay … may result in being added to the IP Ban list»): **no** se puede
  usar el suyo; habría que montar uno propio.

### Eden — salas (`git.eden-emu.dev/eden-emu/eden`, GPL-3.0, C++; heredado de yuzu/Citra)
- Una **sala** es un servidor **ENet sobre UDP 24872** (`DefaultRoomPort` en `src/network/room.h`). El que crea la sala la aloja
  (o se usa el ejecutable dedicado `yuzu_room` / imágenes Docker). Cada paquete LDN de un jugador va a la sala y la sala lo reenvía a
  los miembros de destino (`room.cpp`): **todo el tráfico pasa por la sala**, siempre (relé).
- **Lista pública:** la sala se anuncia por HTTP/JSON a un servicio web aparte (`POST /lobby`, `POST /lobby/{id}`, `GET /lobby`,
  `DELETE /lobby/{id}` en `src/web_service/announce_room_json.cpp`). Por defecto `web_api_url = api.ynet-fun.xyz`
  (`src/common/settings.h`), un servicio de la comunidad, configurable.
- **NAT:** no hay perforación. La guía oficial (`docs/user/Multiplayer.md`) avisa de que una sala de la lista puede no funcionar si el
  anfitrión no abrió el puerto, y `ServerHosting.md` explica montar una sala en un VPS con UDP 24872 abierto. Sala con contraseña,
  máximo de miembros, juego preferido y moderación.

**Conclusión:** ninguno perfora NAT. Ryujinx = lista + directo con UPnP + relé central de reserva; Eden = lista + relé que aloja
alguien con el puerto abierto. Nada de su código nos sirve tal cual (otro lenguaje / GPL-3.0 / protocolo LDN), pero el **diseño** de
Ryujinx es justo el que encaja aquí.

## 2. Las dos piezas

### 2a. Lista de partidas (servicio HTTP/JSON pequeño)
- `POST /v1/games` (anfitrión, al entrar en partida): los mismos campos del anuncio local v4 —`proto`, `version`, `name`, `diff`,
  `minlvl`, `players`, `max`, `lock`, `ely`, `plat`— y nada más. Respuesta: `id` + `secret` (para actualizar/borrar) y la forma de
  conectar (ver 2b). **Sin** nombre de personaje ni IP en la lista pública.
- `PUT /v1/games/{id}` cada 15 s (latido; cambia jugadores/dificultad); caduca a los 45 s sin latido. `DELETE` al salir.
- `GET /v1/games?version=…&proto=…&diff=…&q=…`: el mismo filtro que «Unirse» (dificultad, búsqueda sin tildes), solo partidas de
  la misma versión y protocolo.
- El launcher lo mezcla con la lista local (una columna «Internet» / «Red local»). Dirección del servicio configurable
  (`DM_NET_LOBBY=<url>`, opción en el launcher): cualquiera puede montar el suyo.

### 2b. Llegar al anfitrión a través del NAT (lo difícil)

| Opción | CGNAT / datos móviles | Latencia | Coste | Linux ARM64 + Android |
|---|---|---|---|---|
| **UPnP-IGD / NAT-PMP / PCP** (miniupnpc, BSD-3; libnatpmp) en el anfitrión: abre TCP 4000 y la lista publica IP:puerto | **No** (el router de casa no controla el NAT del operador; móvil casi nunca) | directa (la mejor) | 0 | fácil (C, sin dependencias) |
| **Perforar NAT** (STUN/ICE: **libjuice**, MPL-2.0, C) | a veces: falla con NAT simétrico, frecuente en CGNAT y móvil; necesita TURN de reserva | directa si sale | STUN gratis; TURN = relé | fácil de compilar, **pero es UDP**: el puente es TCP y necesitaría una capa fiable encima (p. ej. libdatachannel/SCTP, MPL-2.0) |
| **GameNetworkingSockets** (Valve, BSD-3) | P2P por ICE + relé propio (TURN) | buena | relé = servidor | pesado (protobuf, OpenSSL/libsodium); compila en ARM64/Android con trabajo; cambia el transporte entero |
| **Relé propio** (como el maestro de Ryujinx o las salas de Eden): anfitrión e invitado se conectan **hacia fuera** a un servidor que empalma los dos sockets | **Sí, siempre** | +1 salto (~10-40 ms dentro de Europa) | ancho de banda del servidor | trivial: es un TCP más; **el puente no cambia** |
| **Red privada integrada**: ZeroTier/**libzt** (BSL 1.1: restricciones de uso) o Tailscale **tsnet** (Go) + **Headscale** (BSD-3) propio | sí (con sus relés DERP / raíces) | buena | servidor de control + relés | libzt es C++ pero licencia no libre; tsnet obliga a meter Go en el APK; la más pesada de integrar |

**Ancho de banda real del puente** (medido en la Odin, anfitrión e invitado quietos en el campamento, incluida la carga inicial):
~0,4 KB/s del anfitrión al invitado y ~0,13 KB/s al revés. En combate será más; contando 2-10 KB/s por sentido, una partida de
una hora son ~10-70 MB por el relé, y **100 partidas a la vez**, ~1-2 MB/s (≈ 3-5 TB al mes si estuvieran siempre llenas).
Un relé de este juego es barato: lo que manda es la latencia, no el volumen.

## 3. Dónde vive el servidor y cuánto cuesta

- Lista + relé caben en **un solo proceso** pequeño (Go o C; sin base de datos: todo en memoria) en el VPS más barato.
- Precios orientativos (comprobar antes de contratar): un VPS ARM o x86 de 1-2 núcleos con ~20 TB de tráfico incluido cuesta
  unos **4-5 € al mes** (p. ej. Hetzner). Hay niveles gratuitos (Oracle Cloud Free Tier con máquinas ARM y 10 TB de salida) pero
  pueden retirar la máquina y piden tarjeta. La lista sola (sin relé) cabría en un plan gratuito de funciones (Cloudflare Workers),
  pero el relé TCP no.
- **Quién lo mantiene:** Adrian (o quien él diga), con una cuenta del proyecto, **no** con su correo personal. Copias de seguridad no
  hacen falta (no guarda nada).
- **Cualquiera puede montar el suyo:** binario + Dockerfile en `dm/tools/online/` y dirección en el launcher. Así una comunidad o
  un grupo de amigos no depende del servidor oficial.

## 4. Seguridad y privacidad

- La lista enseña solo lo del anuncio: nombre de la partida, dificultad, nivel mínimo, jugadores/máximo, candado, versión,
  plataforma, Elysium. Ni IP (la da el servidor solo a quien se une), ni nombre de personaje, ni cuentas.
- **Contraseña:** el reto y respuesta del protocolo 4 sigue igual de punta a punta: el relé solo ve el HMAC, nunca la contraseña.
  Además, el relé exige un **token de un solo uso** por unión (como `ExternalProxyToken` de Ryujinx), para que nadie se cuele en un
  empalme ajeno.
- **Límites:** máximo de partidas y conexiones por IP, tamaño máximo de trama (ya es 0x10000), cortar conexiones sin datos en 60 s,
  límite de peticiones a la lista, y la misma espera tras fallos de contraseña (la hace el anfitrión).
- **Nada del juego** pasa por el servidor salvo el tráfico de la partida (que no contiene archivos del juego; el `.d2s` del invitado
  sí viaja, igual que hoy en la red local). Opcional más adelante: cifrar el canal de punta a punta con una clave derivada del reto
  (o TLS hasta el relé) para que el operador del relé no pueda leer los paquetes.
- Registros del servidor: solo contadores; IPs como mucho unas horas y solo para límites.

## 5. Encaje con lo que hay

- `dm_netprobe.c` sigue hablando su protocolo sobre un socket TCP. Solo cambia **cómo se abre**: además de `connect(ip:puerto)`
  (`DM_NET_JOIN`) y `accept` (`DM_NET_HOST`), un modo relé: `DM_NET_RELAY=<host:puerto>` + `DM_NET_TOKEN=<token>`; el anfitrión abre
  una conexión de control hacia el relé y, por cada invitado, otra que el relé empalma. Por el socket resultante pasa exactamente lo
  mismo que hoy (`H`/`W`/`K`/`J`…).
- El anuncio local `VXIN` y la dirección manual siguen igual. El launcher (Linux y Android) añade la lista de Internet y la registra
  solo si el jugador marca «Partida pública en Internet» al crearla (por defecto, solo red local).
- Android: mismo cliente (HTTP desde Kotlin o desde C con el `curl` que ya usa Linux para actualizar), mismas variables `DM_NET_*`.

## 6. Recomendación y plan

**Hacer lo de Ryujinx, en C/Go propio:** lista + directo con UPnP/NAT-PMP cuando se pueda + relé propio de reserva. El relé es lo
que de verdad hace que funcione con CGNAT y datos móviles (la Thor en 4G/5G) y no toca el puente. La perforación ICE y las redes
integradas no compensan su complejidad para un juego que consume tan poco.

1. **Servidor** (`dm/tools/online/`, Go o C, un binario): lista en memoria con caducidad + relé TCP con tokens. Docker. ~2-3 días.
2. **Puente:** modo relé (`DM_NET_RELAY`, `DM_NET_TOKEN`) en `dm_netprobe.c`, para Linux y Android a la vez. ~1 día + pruebas.
3. **Launchers:** casilla «Partida pública en Internet», lista de Internet junto a la local, dirección del servicio configurable.
   Linux ~1 día; Android, lo mismo en su launcher.
4. **UPnP/NAT-PMP** (miniupnpc + libnatpmp) en el anfitrión: si abre el puerto, la lista ofrece conexión directa y el relé queda
   de reserva (menos latencia, menos coste). ~1 día.
5. Pruebas reales: Odin en wifi de casa ↔ Thor en datos móviles; medir ping con el `0xff 'P'` que ya existe; luego abrir a más gente.
6. Más adelante (si hace falta): cifrado de punta a punta; varios invitados por partida (el puente hoy lleva uno).

**Coste:** ~4-5 € al mes de VPS (o 0 € en un nivel gratuito, con sus riesgos) y una semana de trabajo para tenerlo funcionando en
Linux; Android sigue con el mismo `dm/host` y su launcher.
