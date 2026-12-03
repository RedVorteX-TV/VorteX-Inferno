# Online por Internet, sin servidores

Jugar con un amigo por Internet **sin ningún servidor**: ni lista de partidas, ni relé, ni nada del proyecto en Internet. Todo lo
hacen los dos equipos de los jugadores. (Sustituye a la propuesta anterior con lista y relé en un VPS, commit `aeee026`: descartada.)

## Cómo se usa

**Anfitrión** (pestaña Multijugador → «Crear partida»): poner **«Abrir a Internet: Sí»**. El launcher abre el puerto en el router
y enseña un **código de partida** (`VX-XXXX-XXXX-XXXXX`). Con A se copia. El anfitrión se lo pasa a su amigo **por privado** (un
mensaje, por voz...). Dentro del juego también sale en un aviso, y queda en `DM_HOME/codigo-partida.txt`.

**Invitado** («Unirse a una partida» → **«Código de partida (Internet)»**): escribir el código (o pegarlo: si está copiado, sale
puesto). No importan las mayúsculas, los guiones ni confundir O/0 o I/L. También vale `IPv4:puerto`, `[IPv6]:puerto` o un nombre
(DNS dinámico, Tailscale...). Lo demás es igual que en la red local: versión, contraseña, nivel mínimo y Elysium.

## Cómo funciona

1. **El anfitrión abre su propio puerto** TCP 4000 en el router de su casa, en este orden: **PCP** (RFC 6887) → **NAT-PMP**
   (RFC 6886) → **UPnP-IGD** (búsqueda SSDP en la red local + SOAP `AddPortMapping`). La regla del router se llama «VorteX Inferno»,
   dura 1 h y el juego la renueva cada 15 min. El launcher la quita si al final no se juega abierto a Internet. Si el juego se
   cierra, caduca sola en menos de una hora (apunta a un puerto que ya no escucha nadie).
2. **IP pública:** se la dice el propio router (PCP / NAT-PMP / `GetExternalIPAddress`). **No se pregunta a ningún servicio de fuera.**
   Solo se habla con la puerta de enlace y por multidifusión local (239.255.255.250:1900), y las peticiones HTTP solo van a
   direcciones privadas.
3. **IPv6:** si el equipo tiene una IPv6 global, también sale un código IPv6, con el mismo puerto y sin NAT. El puente escucha en
   IPv6 e IPv4 a la vez (`IPV6_V6ONLY=0`). Que entre depende del cortafuegos del router o del operador.
4. **El código** es base32 Crockford de `{etiqueta, IP, puerto, CRC-8}`: 13 cifras para IPv4 y 32 para IPv6. El CRC detecta erratas.
   No es secreto: solo es una forma cómoda de dictar «IP:puerto».
5. **El invitado** pone el código en `DM_NET_JOIN` y el puente (`dm_netprobe.c`) conecta directamente. Lo que pasa por el socket es
   exactamente el protocolo de siempre (`H`/`W`/`K`/`J`...): **el protocolo del puente no cambia** (sigue siendo `DM_NET_PROTO` 4).

## Límites

- **CGNAT** (el operador comparte una IP entre muchos clientes; habitual en datos móviles y en algunas fibras): el router no puede
  abrir nada hacia Internet. Se detecta, porque la IP «externa» que da el router es privada o está en 100.64/10, y se avisa. Queda
  IPv6 o una VPN entre los dos jugadores (Tailscale, ZeroTier) con la dirección manual, como antes.
- **Router sin UPnP / NAT-PMP / PCP:** se avisa de abrir a mano `TCP 4000 → <IP del equipo>`. Con el puerto abierto así, el código
  no sale solo: el invitado usa `IP-pública:4000`.
- **Probarlo desde la misma casa:** conectar a la IP pública propia depende de que el router haga *hairpin NAT*. La prueba buena es
  un invitado de fuera (p. ej. un móvil con datos).
- Un invitado a la vez, como en la red local.

## Seguridad y privacidad

- El código **lleva la IP pública del anfitrión**: hay que pasarlo solo a quien se quiera invitar. No se publica en ningún sitio.
- **Contraseña** recomendada para partidas abiertas a Internet: reto y respuesta HMAC-SHA256 (la contraseña no viaja). 3 fallos
  seguidos → esperas crecientes por IP. Con IPv6 la espera se aplica a toda la /64, para que no se pueda esquivar cambiando de
  dirección.
- El puerto abierto solo lleva al puente, que exige la misma versión del juego, la misma versión de VorteX Inferno y el mismo
  protocolo antes de aceptar nada, y admite un solo invitado.

## Por qué así (y lo que se hace para no dar motivos a una reclamación DMCA)

Esto no es asesoramiento legal. Son las decisiones de diseño que reducen el riesgo en lo que depende del online:

- **No hay ningún servidor ni servicio del proyecto.** No hay nada que dé de alta o coordine partidas para el público, que funcione
  como sustituto de un servicio en línea oficial, o que se pueda señalar como «el servidor de VorteX Inferno».
- **Sin lista pública ni descubrimiento por Internet.** Las partidas solo existen entre quienes se pasan el código por privado,
  como una partida en red local a distancia.
- **No se contacta con servicios de terceros** (ni del fabricante del juego, ni para saber la IP). No se emula ni se imita ningún
  servicio oficial ni su protocolo.
- **Nada del juego viaja ni está en el repositorio.** Solo pasa el tráfico de la partida entre los dos equipos (y el personaje del
  invitado, como en la red local). El código del online es propio y no lleva datos ni marcas del juego.
- **Se quita borrando un archivo** (ver abajo), por si alguna vez hace falta retirarlo deprisa.

## Quitarlo del proyecto

Todo el online está en **`dm/host/dm_online.h`** (solo cabecera, POSIX puro). El puente y el launcher lo usan así:

```c
#if __has_include("dm_online.h")   // VX_ONLINE
#include "dm_online.h"             // define VX_ONLINE
#endif
...
#ifdef VX_ONLINE ... #endif
```

- **Para quitarlo:** `git rm dm/host/dm_online.h`. Compila igual, sin el online: la opción y la fila desaparecen y `DM_NET_JOIN` vuelve
  a aceptar solo `IPv4:puerto`. No hay listas de fuentes que tocar, ni en Linux ni en Android. Comprobado: los dos archivos compilan
  sin errores con y sin la cabecera.
- Para limpiar también los bloques que quedan desactivados: `git grep -n VX_ONLINE` y borrar cada `#ifdef VX_ONLINE … #endif`.
  También se puede borrar este documento.
- Lo que **no** es del online y se queda: el puente escucha en IPv6 además de IPv4 (también vale para Tailscale o una red local IPv6).

## Variables

| Variable | Dónde | Qué |
|---|---|---|
| `DM_NET_PUBLIC=1` | anfitrión | abrir la partida a Internet (el puerto de `DM_NET_HOST` en el router) y sacar el código |
| `DM_NET_JOIN=<código>` | invitado | además de `IP:puerto`: código `VX-…`, `[IPv6]:puerto`, IPv6 sola o `nombre[:puerto]` (puerto 4000 si no se pone) |

`launcher.cfg`: `net_public=0/1` (se recuerda) y `net_code=` (lo último que se escribió).

## Android

Usa el mismo `dm/host` (el puente y `dm_online.h`): al recompilar, el juego ya abre el puerto, renueva la regla, saca el código
(aviso y `codigo-partida.txt`) y acepta códigos en `DM_NET_JOIN`. En el launcher de Android hace falta:
- Permiso `INTERNET` (ya hace falta para la red local). La búsqueda SSDP no necesita `MulticastLock`: la respuesta llega por unicast.
- Si `/proc/net/route` no se puede leer, se prueba con la `.1` de la red local para PCP/NAT-PMP, y UPnP no necesita la puerta de enlace.
- **Crear partida:** fila «Abrir a Internet» → `DM_NET_PUBLIC=1`. Para enseñar el código antes de jugar, el launcher puede leer
  `codigo-partida.txt` o hacer lo mismo que `vxo_open()`. Si no, sale en el aviso dentro del juego.
- **Unirse:** campo «Código de partida» → `DM_NET_JOIN=<lo escrito>` tal cual. El puente lo entiende. Para comprobar la contraseña
  antes de arrancar, se decodifica con el mismo formato (ver `vxo_code_read`).
- Textos (es/en): «Abrir a Internet» / «Open to the Internet», «Código de partida (Internet)» / «Game code (Internet)», «Código
  copiado.» / «Code copied.», «Código no válido» / «Invalid code». Los avisos del juego salen del puente (ya traducidos).

## Pruebas hechas (Odin, 3 dic 2026)

- Códigos de ida y vuelta (IPv4 / IPv6, minúsculas, una cifra cambiada → rechazado). `vxo_resolve` con código, `IP:puerto`,
  `[::1]:4000`, nombre y basura.
- Router real de casa: UPnP (WANIPConnection:2) abre TCP 4000, da la IP pública y borra la regla (un segundo borrado falla, como
  debe).
- Juego: anfitrión con `DM_NET_PUBLIC=1` (UPnP, código en el registro y en `codigo-partida.txt`) + invitado con
  `DM_NET_JOIN=vx-…` (código de 127.0.0.1:4000, en minúsculas) → aceptado, en la partida, posiciones y salida como siempre.
- Launcher: capturas de «Abrir a Internet: Sí» con el código y de la fila «Código de partida».
- **Falta:** un invitado de verdad desde fuera de casa (móvil con datos → Odin en la wifi de casa).
