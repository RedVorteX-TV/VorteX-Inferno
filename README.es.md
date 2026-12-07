# VorteX Inferno

**Diablo II: Resurrected (versión de Nintendo Switch con la expansión Reign of the Warlock) funcionando de forma nativa en consolas portátiles Linux ARM64 —como la AYN Odin 3 con ArmadaOS— y en Android ARM64, con tus propios archivos del juego.**

VorteX Inferno es un fork del port para móviles de [jhaizhou-ops](https://github.com/jhaizhou-ops) (licencia MIT), el «proyecto original» de aquí abajo. Parte de su capa de compatibilidad y añade el soporte de Linux ARM64, la actualización 1.0.35 del juego, un multijugador experimental de hasta 8 jugadores (red local, VPN o Internet, sin servidores), un launcher pensado para mando y varias mejoras de juego.

English: [README.md](README.md) · Canal de YouTube del proyecto: [RedVorteX-TV](https://youtube.com/@redvortex-tv) (consolas Android, handhelds y ports de juegos)

> **No es un producto oficial y no incluye nada del juego.** Necesitas tu propia copia de la versión de Switch (juego base + actualización 1.0.35) y tus propias claves (`prod.keys`), sacadas de tu consola. Ver [Aviso legal](#aviso-legal).

<p align="center"><img src="docs/images/launcher_game_es.png" width="720" alt="Launcher de VorteX Inferno, pestaña Juego"></p>

---

## Qué es

- **El propio programa del juego (ARM64) ejecutándose directamente** en el dispositivo, sin emular la CPU. Switch, la Odin 3 y los móviles Android usan el mismo tipo de procesador; solo se reescriben las pocas instrucciones que no pueden ejecutarse tal cual fuera de la Switch.
- **Los servicios que el juego espera** (sistema de archivos, gráficos, audio, mandos) los da un pequeño *host*. La API gráfica de Switch (NVN) está reimplementada sobre **Vulkan**.
- **Nada del juego va en este repositorio, en la AppImage ni en el APK.** Tú generas en tu dispositivo, con tus archivos, un *paquete de importación* (programa del juego reescrito, shaders traducidos, overlay de la interfaz). Ese paquete es contenido del juego: es solo para ti.

<p align="center"><img src="docs/images/how_it_works_es.svg" width="900" alt="Cómo funciona: tus archivos, Preparar el juego en tu dispositivo, paquete de importación, a jugar"></p>

## Qué añade VorteX Inferno sobre el proyecto original

| Novedad | Detalle |
|---|---|
| **Linux ARM64 (AppImage)** | Port para distros ARM64 con glibc, pensado para ArmadaOS en la AYN Odin 3 / Thor. Launcher propio para mando, teclado o pantalla táctil, con dos pestañas: **Juego** (idioma del juego y de las voces, resolución, calidad 3D, límite de FPS, **contador de FPS**, zona muerta, **vibración del mando**, iconos de botones, ventana, actualizaciones) y **Multijugador**. Se cambia de pestaña con R1 / L1. Teclado en pantalla para nombres y contraseñas, y aviso cuando sale una versión nueva. |
| **Instalación sin terminal** | En Linux desde la propia AppImage («Preparar el juego» en el launcher, el instalador va dentro), y en Android desde la propia app: eliges tus `.nsp` (juego base, actualización 1.0.35 y DLC Reign of the Warlock) y tu `prod.keys`, y se encarga de extraer, generar el paquete, verificarlo e instalarlo. |
| **Juego 1.0.35 (3.4.95035)** | Todo el port se ha migrado a la última actualización. Si ya tenías extraída la 1.0.34, basta con el NSP de la actualización 1.0.35 (no hace falta el base). |
| **Multijugador (experimental)** | De **2 a 8 jugadores** (4 por defecto). Partidas con nombre, nivel mínimo del personaje y contraseña opcional. Te unes desde la lista de la red local (filtro de dificultad y búsqueda por nombre), con una dirección (Tailscale, ZeroTier) o por Internet con un **código de partida**, sin servidores. Linux y Android juegan juntos. Detalles: [docs/MULTIJUGADOR.md](docs/MULTIJUGADOR.md) y [docs/ONLINE.md](docs/ONLINE.md). |
| **Vibración y contador de FPS** | La vibración del propio juego (hechizos, golpes, daño recibido), como en consola, en Linux y Android (en Android vibra el mando si tiene motores; si no, la consola o el móvil); y un contador en pantalla de los FPS reales. Las dos se activan o desactivan en el launcher. |
| **Crónicas: quedarse con la mejor** | Al guardar un único o un objeto de conjunto que ya tienes en las Crónicas, primero se comparan: a mano te sale un aviso con cuántas tiradas son mejores y peores, y si lo vuelves a guardar se cambian; el botón Depositar solo cambia los que son mejores en todo y te deja los dudosos para que elijas tú. |
| **Alijo compartido por tipo de personaje** | Los personajes Elysium y los normales tienen cada uno su propio alijo compartido (y sus Crónicas), para que el botín de Elysium no pase a los normales. Nadie pierde lo que tenía: el alijo de siempre se queda para el tipo de personaje que ya había en tu partida (si tienes algún Elysium, para ellos; si solo tienes normales, para los normales) y el otro tipo empieza con uno vacío. Se decide una sola vez y ya no cambia. |
| **Transfiguración con tintes** | Pestaña *Apariencia* en Charsi: cambia el aspecto de un objeto equipado y lo tiñe con una gema. Se desbloquea en cada dificultad con la misión del Martillo Horádrico. |
| **Desengarzar** | Ral + pergamino de portal en el cubo, junto al objeto, vacía sus engarces sin destruir lo que tenían. |
| **Comparación de objetos** | El tooltip muestra cómo cambian tus estadísticas (FCR, FHR, IAS, resistencias, vida, maná, habilidades, requisitos…) si te pones ese objeto. Con mando, **X** en el inventario fija la comparación. |
| **Android con launcher propio** | Las mismas dos pestañas y opciones que en Linux, con todo el multijugador. Prepara el juego en el propio teléfono a partir de tus archivos (sin PC), con un botón para apagar las pantallas mientras trabaja y un sonido al terminar. En el idioma del sistema (español, inglés, portugués, francés, alemán, italiano, ruso, polaco, coreano, japonés y chino). Vibración del mando y contador de FPS, elección del **driver gráfico** en GPU Adreno (por ejemplo Mesa Turnip) y **Mesa PanVK integrado** para GPU Mali, compartir el diagnóstico e informar de fallos en GitHub, y aviso de versiones nuevas. |

La transfiguración, el desengarzado y la comparación vienen de [Rakanishu](#créditos) (N1v0k, MIT), adaptados a la 1.0.35, sin el simulador de combate ni la recomendación de equipo, y con sus textos en el idioma elegido en el launcher.

### Lo que conserva del proyecto original

Controles táctiles completos y soporte de mando, Greater Rift de 100 niveles, Boss Rush, modo Elysium y Kill Board, alijo Chronicle, Trove y Pouch, recogida automática, filtro de botín, asistente de palabras rúnicas, autopociones, exportar / importar partidas y seis idiomas (español, inglés, chino, ruso, coreano y portugués).

## El launcher

El mismo launcher en Linux y en Android (en Android, con los controles del propio sistema). Estas capturas son del de Linux:

| Multijugador: crear partida | Multijugador: unirse |
|---|---|
| <img src="docs/images/launcher_host_es.png" alt="Crear partida: nombre, nivel mínimo, máximo de jugadores, contraseña, abrir a Internet"> | <img src="docs/images/launcher_join_es.png" alt="Unirse: filtro de dificultad, búsqueda, lista de la red local, dirección manual y código de partida"> |

- **Crear partida:** nombre (vacío: «Partida de &lt;tu personaje&gt;»), nivel mínimo del personaje, máximo de jugadores (de 2 a 8), contraseña y «Abrir a Internet».
- **Unirse:** las partidas de tu red salen solas con su dificultad, jugadores, nivel mínimo y un candado si tienen contraseña. Las de otra versión salen en gris. Debajo, la dirección manual y el código de partida.
- Los nombres y contraseñas se escriben con el teclado en pantalla (mando, táctil o teclado):

<p align="center"><img src="docs/images/launcher_osk_es.png" width="560" alt="Teclado en pantalla"></p>

## Versiones compatibles

| | Estado | Requisitos |
|---|---|---|
| **Linux ARM64** (ArmadaOS y otras distros con glibc) | Principal; probado en AYN Odin 3 | GPU con Vulkan (Mesa / Turnip), ~20 GB libres para instalar (quedan ~9 GB) |
| **Android ARM64** | Experimental; probado en AYN Thor | Android 12 o superior, Vulkan 1.1, ~10 GB libres. En GPU Adreno puedes usar, si quieres, tu propio driver de Vulkan; en GPU Mali va incluido Mesa PanVK |
| **Juego** | Obligatorio | Versión de Switch **1.0.35** (`v2293760`, juego 3.4.95035) + juego base + DLC **Reign of the Warlock** |

- La **1.0.34** solo funciona con la versión anterior del port para Linux, que se queda como está y **ya no recibe mantenimiento**. Todo lo nuevo es para la 1.0.35.
- Para el **multijugador**, todos los jugadores tienen que llevar **la misma versión de VorteX Inferno** (Linux y Android de la misma *release*; el launcher te enseña la tuya). El anfitrión rechaza la conexión si no coinciden la versión del juego o la del protocolo del multijugador.
- Otros sistemas del proyecto original (iOS, macOS, HarmonyOS) **no están soportados** en este fork.

## Instalación en Linux (Odin 3 con ArmadaOS)

La AppImage lleva dentro su propio instalador: solo hace falta la AppImage y tus archivos, sin terminal.

1. Descarga de *Releases* `vortex-inferno-…-aarch64.AppImage`.
2. Pon en la consola tus archivos (en tu carpeta personal o en la SD): el juego base (`.nsp`), la actualización 1.0.35 (`.nsp`), el DLC Reign of the Warlock (`.nsp`) y tu `prod.keys`.
3. Abre la AppImage (en modo escritorio: hazla ejecutable en sus propiedades o con `chmod +x` y dale doble clic). Como el juego aún no está preparado, el launcher muestra **«Preparar el juego»**: eliges con el mando los archivos y dónde instalarlo, y lo hace todo él (extracción, paquete, comprobación) enseñando el progreso.
4. Al acabar queda instalada en `~/Games/VorteX-Inferno/vortex-inferno.AppImage` (con acceso en el menú de aplicaciones; sirve para añadirla a Steam o al modo Gaming).

**Si vienes de la 1.0.34:** el instalador detecta tu extracción anterior y solo te pide la actualización 1.0.35.

**Actualizaciones:** el launcher te avisa cuando sale una versión nueva y se actualiza desde ahí. No vuelve a pedirte tus archivos: si la versión nueva lo necesita, rehace el paquete del juego él solo en unos minutos (te lo indica en pantalla).

Más detalles del port de Linux (cómo funciona, compilarlo tú, problemas conocidos): [dm/linux/README.es.md](dm/linux/README.es.md).

## Instalación en Android

El APK prepara el juego él solo en el teléfono, igual que «Preparar el juego» en Linux; no hace falta PC.

1. Copia al teléfono tus archivos sacados de tu Switch: el juego base (`.nsp`), la actualización 1.0.35 (`.nsp`, `v2293760`), el DLC Reign of the Warlock (`.nsp`) y tu `prod.keys`.
2. Instala `VorteX-Inferno-android.apk` (de *Releases*) y ábrelo.
3. Pulsa **«Preparar el juego»** y sigue los pasos: **1) tu prod.keys** (va primero: sin él no se reconocen los `.nsp`), 2) juego base, 3) actualización 1.0.35 y 4) DLC. Cada archivo se comprueba al elegirlo; también hay un atajo para elegir los cuatro a la vez.
4. Pulsa **«Preparar el juego»**. Extrae el juego de tus `.nsp` comprobando cada archivo, adapta el programa para Android, genera la interfaz y traduce los sombreadores. Tarda entre 10 y 30 minutos según el móvil y sigue aunque salgas de la app. Mientras tanto puedes **apagar las pantallas** con un botón (se encienden al tocar o pulsar un botón del mando); un sonido te avisa al terminar.
5. Al terminar, vuelve al launcher y dale a **Jugar**.

- Hacen falta unos **10 GB libres**. Antes de empezar eliges **dónde instalarlo**: memoria interna o tarjeta SD (carpeta privada de la app, sin permisos especiales) u otra carpeta (pide el permiso de «todos los archivos»). El paquete (~0,7 GB) va siempre en la memoria interna.
- **Liberar espacio:** al terminar (y desde el launcher) puedes borrar los `.nsp` que usaste; el juego ya no los necesita, tampoco para actualizar la app.
- **Desinstalar el juego:** botón en el launcher. Borra el juego preparado y los datos extraídos; tus partidas se conservan salvo que marques lo contrario.
- Al **actualizar la app** no hay que volver a elegir los `.nsp`: si hace falta, solo rehace el paquete en unos minutos.
- Si se corta (falta de espacio, cancelas…), al reintentar sigue donde se quedó.
- **Alternativa avanzada:** también puedes hacer el paquete en Linux con `bash ~/vortex-inferno-build/src/dm/linux/tools/android_pack.sh` (o en un PC con `dm/tools/vortex_android.py`), copiar la carpeta `VorteX Inferno` a `Download/` y usar «Jugar igualmente» en el launcher.

### Driver gráfico (GPU Adreno y Mali, solo Android)

En la pestaña **Juego**, **«Driver gráfico (Vulkan)»** elige qué driver de Vulkan usa el juego:

- **Del sistema:** el que trae tu consola o móvil. Es el recomendado en GPU Adreno.
- **Mesa PanVK integrado (GPU Mali):** la app trae el driver libre de Mesa para Mali ([panvk-kbase-android](https://github.com/zenithblue-oss/panvk-kbase-android), versión 26.3.1) y lo usa por defecto mientras no elijas otro. Es experimental. Si con él el juego se cierra al arrancar dos veces seguidas, el launcher vuelve solo al del sistema y te avisa.
- **Un driver propio:** «Añadir driver (.zip)» instala un paquete de driver de AdrenoTools (por ejemplo **Mesa Turnip**), los mismos `.zip` que usan emuladores como Eden. Se guardan dentro de la app y se quitan con «Quitar». En una Mali sirve para poner una versión de PanVK más nueva que la integrada (el paquete «adrenotools» de cada versión de panvk-kbase-android) sin esperar a que se actualice la app.

Si con un driver el juego no arranca o se ve mal, vuelve a «Del sistema». Si el driver no se puede cargar, el juego vuelve solo al del sistema y lo apunta en el registro. La opción solo aparece en aparatos con GPU Adreno (Snapdragon) o Mali (MediaTek, Exynos, Tensor, Unisoc…). En Linux no hace falta: ArmadaOS usa Mesa directamente.

### Problemas e informes de fallos

- **«Compartir diagnóstico (registro del juego)»** manda el registro (esta sesión y la anterior) con la app que quieras. Si el juego se ha cerrado de golpe, hazlo antes de volver a abrirlo.
- **«Informar de un fallo en GitHub»** guarda el diagnóstico en `Download/VorteX Inferno/diagnostico` y abre una incidencia ya rellenada: adjunta el archivo y envíala con tu cuenta.

## Multijugador

<p align="center"><img src="docs/images/multiplayer_es.svg" width="900" alt="Multijugador: anfitrión e invitados por red local, VPN o Internet con código de partida"></p>

- **Crear partida:** en la pestaña **Multijugador**, «Crear partida». Tu partida escucha en el puerto TCP **4000** y se anuncia en la red local (UDP 4001). De **2 a 8 jugadores** contándote a ti (4 por defecto; más de 4 puede ir lento si tu equipo no es potente). Opcional: nombre, nivel mínimo del personaje y contraseña (no viaja por la red: se comprueba con un reto).
- **Unirse:** eliges la partida de la lista de la red local (filtro de dificultad, búsqueda por nombre) o escribes `IP:puerto`. Funciona también por **Tailscale o ZeroTier**, sin abrir puertos en el router.
- **Por Internet, sin servidores:** el anfitrión activa **«Abrir a Internet»**; el launcher abre el puerto en el propio router (PCP, NAT-PMP o UPnP) y enseña un **código de partida** (`VX-…`) para pasárselo a tu amigo por privado. El código lleva tu IP pública: no lo publiques. No funciona detrás de CGNAT (habitual con datos móviles); en ese caso, usa una VPN. Detalles: [docs/ONLINE.md](docs/ONLINE.md).
- Antes de arrancar, el launcher **lo comprueba con el anfitrión** (contraseña, versión, si está llena…) y te dice por qué si no puedes entrar.
- **Elysium y normales no se mezclan:** a una partida Elysium solo se entra con un personaje Elysium, y a una normal con uno normal (si no, el launcher te dice por qué). Cada jugador usa el alijo compartido de su tipo de personaje.
- El anfitrión guarda el personaje de cada invitado y se lo devuelve, así que lo que consigas en su partida se queda en tu personaje.
- En Android, mientras hospedas, no salgas de la app ni apagues la pantalla: Android la suspende y los demás se desconectan.

Protocolo y detalles técnicos: [docs/MULTIJUGADOR.md](docs/MULTIJUGADOR.md).

## Compilar desde el código

- **Linux (AppImage):** `dm/linux/tools/build_appimage.sh` (ver [dm/linux/README.es.md](dm/linux/README.es.md)). El instalador todo en uno se genera con `dm/linux/tools/make_installer.sh`.
- **Android (APK):** `gradle -p dm/android :app:assembleDebug` con el SDK 36 y el NDK 29 (ver [dm/android/README.md](dm/android/README.md)). Para que el APK pueda preparar el juego en el teléfono, añade `-PdmPythonRuntime=<carpeta>` (Python 3.14 para Android y sus paquetes, con `dm/android/python/build_runtime.sh`) y `-PdmShaderXlate=<carpeta>` (traductor de sombreadores, con `dm/android/shaders/build_xlate.sh android`). Sin Gradle: `dm/android/tools/manual_build/` (`native.sh` y `apk.sh`, con un kit externo).

Algunas herramientas compartidas por Linux y Android (generador del overlay, controles táctiles) siguen en `dm/ios/` por herencia del proyecto original. Ya no hay código de la app de iOS; solo se ha mantenido el nombre de la carpeta.

## Créditos

- **El port para móviles original de [jhaizhou-ops](https://github.com/jhaizhou-ops)** y sus colaboradores (MIT): la capa de compatibilidad, el host, los controles, los modos de juego y casi todo lo que hace funcionar este proyecto. Entre ellos, **@yyan160** (port de Android), **@biglawine** (motor NVN→Vulkan) y **@vickwv**.
- **Rakanishu** de **N1v0k** (MIT): transfiguración con tintes, desengarzado, comparación de objetos y el constructor del juego en el teléfono para Android (lector de `.nsp`, Python para Android y ejecutor de pasos).
- Software de terceros incluido o usado: Ryujinx (traductor de shaders, MIT), deko3d (zlib), nvn.h (MIT), libdeflate (MIT), bcdec (MIT/Unlicense), FLIP (BSD-3), volk (MIT) y libadrenotools (BSD-2) para elegir el driver gráfico en Android, Mesa PanVK de [panvk-kbase-android](https://github.com/zenithblue-oss/panvk-kbase-android) (MIT; se descarga al compilar el APK, con su aviso de licencia dentro) como driver integrado para GPU Mali, font8x8 (dominio público) para el launcher de Linux, Capstone, Unicorn, hactool y el resto que se lista en [docs/DEPENDENCIES.md](docs/DEPENDENCIES.md).
- El icono parte del del proyecto original, con el texto en la tipografía Cinzel (SIL Open Font License).
- Port de Linux, migración a la 1.0.35, multijugador, launcher de Android y elección del driver gráfico: **RedVorteX-TV** ([canal de YouTube](https://youtube.com/@redvortex-tv)).

## Aviso legal

**Necesitas tener el juego, incluida la expansión Reign of the Warlock.** VorteX Inferno es un proyecto independiente y sin ánimo de lucro. No está afiliado, patrocinado ni respaldado por Blizzard Entertainment ni por Nintendo. Diablo y Blizzard Entertainment son marcas de Blizzard Entertainment, Inc.; Nintendo Switch es una marca de Nintendo.

Este repositorio, la AppImage y el APK no contienen archivos del juego ni claves, y no enlazan a ninguna descarga de ellos. Úsalo solo con una copia que sea tuya y con claves sacadas de tu propia consola. El paquete que generas contiene contenido del juego: no lo compartas.

## Licencia

MIT, como el proyecto original. Ver [LICENSE](LICENSE).

**¿Vas a reutilizar este código?** Si tomas código de VorteX Inferno (por ejemplo el multijugador, el modo por Internet o los launchers), la licencia te obliga a conservar sus avisos de copyright, que incluyen el enlace al canal. Además te pedimos, como favor, que menciones VorteX Inferno en tu README o en los créditos con un enlace a [RedVorteX-TV](https://youtube.com/@redvortex-tv). ¡Gracias!
