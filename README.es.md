# VorteX Inferno

**Diablo II: Resurrected (versión de Nintendo Switch con la expansión Reign of the Warlock) funcionando de forma nativa en consolas portátiles Linux ARM64 —como la AYN Odin 3 con ArmadaOS— y en Android ARM64, con tus propios archivos del juego.**

VorteX Inferno es un fork del port para móviles de [jhaizhou-ops](https://github.com/jhaizhou-ops) (licencia MIT), el «proyecto original» de aquí abajo. Parte de su capa de compatibilidad y añade el soporte de Linux ARM64, la actualización 1.0.35 del juego, un multijugador experimental por red local o VPN y varias mejoras de juego.

English: [README.md](README.md) · Canal de YouTube del proyecto: [RedVorteX-TV](https://youtube.com/@redvortex-tv)

> **No es un producto oficial y no incluye nada del juego.** Necesitas tu propia copia de la versión de Switch (juego base + actualización 1.0.35) y tus propias claves (`prod.keys`), sacadas de tu consola. Ver [Aviso legal](#aviso-legal).

---

## Qué es

- **El propio programa del juego (ARM64) ejecutándose directamente** en el dispositivo, sin emular la CPU. Switch, la Odin 3 y los móviles Android usan el mismo tipo de procesador; solo se reescriben las pocas instrucciones que no pueden ejecutarse tal cual fuera de la Switch.
- **Los servicios que el juego espera** (sistema de archivos, gráficos, audio, mandos) los da un pequeño *host*. La API gráfica de Switch (NVN) está reimplementada sobre **Vulkan**.
- **Nada del juego va en este repositorio, en la AppImage ni en el APK.** Tú generas en tu dispositivo, con tus archivos, un *paquete de importación* (programa del juego reescrito, shaders traducidos, overlay de la interfaz). Ese paquete es contenido del juego: es solo para ti.

## Qué añade VorteX Inferno sobre el proyecto original

| Novedad | Detalle |
|---|---|
| **Linux ARM64 (AppImage)** | Port para distros ARM64 con glibc, pensado para ArmadaOS en la AYN Odin 3 / Thor. Launcher propio para mando: idioma del juego y de las voces, resolución, calidad 3D, límite de FPS, zona muerta, iconos de botones y multijugador. |
| **Instalación sin terminal** | En Linux desde el launcher («Preparar el juego») o con `run_1035.sh`, y en Android desde la propia app: eliges tus `.nsp` (juego base, actualización 1.0.35 y DLC Reign of the Warlock) y tu `prod.keys`, y se encarga de extraer, generar el paquete, verificarlo e instalarlo. |
| **Juego 1.0.35 (3.4.95035)** | Todo el port se ha migrado a la última actualización. Si ya tenías extraída la 1.0.34, basta con el NSP de la actualización 1.0.35 (no hace falta el base). |
| **Multijugador (experimental)** | Una consola crea la partida y otra se une, por la red local o por una VPN tipo Tailscale/ZeroTier. Lista automática de partidas de la red local y dirección manual. Linux ↔ Linux y Linux ↔ Android. Detalles: [docs/MULTIJUGADOR.md](docs/MULTIJUGADOR.md). |
| **Transfiguración con tintes** | Pestaña *Apariencia* en Charsi: cambia el aspecto de un objeto equipado y lo tiñe con una gema. Se desbloquea en cada dificultad con la misión del Martillo Horádrico. |
| **Desengarzar** | Ral + pergamino de portal en el cubo, junto al objeto, vacía sus engarces sin destruir lo que tenían. |
| **Comparación de objetos** | El tooltip muestra cómo cambian tus estadísticas (FCR, FHR, IAS, resistencias, vida, maná, habilidades, requisitos…) si te pones ese objeto. Con mando, **X** en el inventario fija la comparación. |
| **Android con launcher propio** | Prepara el juego en el propio teléfono a partir de tus archivos (sin PC), las mismas opciones que Linux (resolución, calidad 3D, límite de FPS, zona muerta, iconos de botones y voces), idioma del juego, multijugador (crear / unirse / lista de partidas), aviso de versiones nuevas y acceso al canal. Instalable junto a VorteX Inferno sin pisarlo. |

La transfiguración, el desengarzado y la comparación vienen de [Rakanishu](#créditos) (N1v0k, MIT), adaptados a la 1.0.35, sin el simulador de combate ni la recomendación de equipo, y con sus textos en el idioma elegido en el launcher.

### Lo que conserva del proyecto original

Controles táctiles completos y soporte de mando, Greater Rift de 100 niveles, Boss Rush, modo Elysium y Kill Board, alijo Chronicle, Trove y Pouch, recogida automática, filtro de botín, asistente de palabras rúnicas, autopociones, exportar / importar partidas y seis idiomas (español, inglés, chino, ruso, coreano y portugués).

## Versiones compatibles

| | Estado | Requisitos |
|---|---|---|
| **Linux ARM64** (ArmadaOS y otras distros con glibc) | Principal; probado en AYN Odin 3 | GPU con Vulkan (Mesa / Turnip), ~20 GB libres para instalar (quedan ~9 GB) |
| **Android ARM64** | Experimental | Android 12 o superior, Vulkan 1.1, ~10 GB libres |
| **Juego** | Obligatorio | Versión de Switch **1.0.35** (`v2293760`, juego 3.4.95035) + juego base + DLC **Reign of the Warlock** |

- La **1.0.34** solo funciona con la versión anterior del port para Linux, que se queda como está y **ya no recibe mantenimiento**. Todo lo nuevo es para la 1.0.35.
- Para el **multijugador**, todos los jugadores tienen que llevar **la misma versión de VorteX Inferno** (Linux y Android de la misma *release*). El anfitrión rechaza la conexión si no coinciden la versión del juego o la del protocolo del multijugador; las demás diferencias entre versiones no se detectan y pueden dar fallos.
- Otros sistemas del proyecto original (iOS, macOS, HarmonyOS) **no están soportados** en este fork.

## Instalación en Linux (Odin 3 con ArmadaOS)

1. Descarga de *Releases* `run_1035.sh` y `vortex-inferno-…-aarch64.AppImage`, y déjalos en la misma carpeta.
2. Pon en la consola tus archivos: el juego base (`.nsp`), la actualización 1.0.35 (`.nsp`), el DLC Reign of the Warlock (`.nsp`) y tu `prod.keys`.
3. Ejecuta:
   ```sh
   bash run_1035.sh --appimage=vortex-inferno-3.4.95035-r46-aarch64.AppImage
   ```
   O abre directamente la AppImage: si el juego no está preparado, el launcher muestra **«Preparar el juego»** y lo hace todo eligiendo los archivos con el mando.
4. Al acabar queda instalada en `~/Games/VorteX-Inferno/vortex-inferno.AppImage` (con acceso en el menú de aplicaciones; sirve para añadirla a Steam).

**Si vienes de la 1.0.34:** el instalador detecta tu extracción anterior y solo te pide la actualización 1.0.35.

Más detalles del port de Linux (cómo funciona, compilarlo tú, problemas conocidos): [dm/linux/README.es.md](dm/linux/README.es.md).

## Instalación en Android

El APK prepara el juego él solo en el teléfono, igual que «Preparar el juego» en Linux; no hace falta PC.

1. Copia al teléfono tus archivos sacados de tu Switch: el juego base (`.nsp`), la actualización 1.0.35 (`.nsp`, `v2293760`), el DLC Reign of the Warlock (`.nsp`) y tu `prod.keys`.
2. Instala `VorteX-Inferno-android.apk` (de *Releases*) y ábrelo.
3. Pulsa **«Preparar el juego»** y sigue los pasos: **1) tu prod.keys** (va primero: sin él no se reconocen los `.nsp`), 2) juego base, 3) actualización 1.0.35 y 4) DLC. Cada archivo se comprueba al elegirlo; también hay un atajo para elegir los cuatro a la vez.
4. Pulsa **«Preparar el juego»**. Extrae el juego de tus `.nsp` comprobando cada archivo, adapta el programa para Android, genera la interfaz y traduce los sombreadores. Tarda entre 10 y 30 minutos según el móvil y sigue aunque salgas de la app.
5. Al terminar, vuelve al launcher y dale a **Jugar**.

- Hacen falta unos **10 GB libres**. Antes de empezar eliges **dónde instalarlo**: memoria interna o tarjeta SD (carpeta privada de la app, sin permisos especiales) u otra carpeta (pide el permiso de «todos los archivos»). El paquete (~0,7 GB) va siempre en la memoria interna. Después puedes borrar tus `.nsp` del teléfono.
- **Liberar espacio:** al terminar (y desde el launcher) puedes borrar los `.nsp` que usaste; el juego ya no los necesita, tampoco para actualizar la app.
- **Desinstalar el juego:** botón en el launcher. Borra el juego preparado y los datos extraídos; tus partidas se conservan salvo que marques lo contrario.
- Al **actualizar la app** no hay que volver a elegir los `.nsp`: si hace falta, solo rehace el paquete en unos minutos.
- Si se corta (falta de espacio, cancelas…), al reintentar sigue donde se quedó.
- **Alternativa avanzada:** también puedes hacer el paquete en Linux con `bash ~/vortex-inferno-build/src/dm/linux/tools/android_pack.sh` (o en un PC con `dm/tools/vortex_android.py`), copiar la carpeta `VorteX Inferno` a `Download/` y usar «Jugar igualmente» en el launcher.

## Multijugador

- **Crear partida:** tu partida escucha en el puerto TCP **4000** y se anuncia en la red local (UDP 4001).
- **Unirse:** eliges la partida de la lista de la red local o escribes `IP:puerto`. Funciona también por Tailscale o ZeroTier, sin abrir puertos en el router.
- De momento se une **un invitado a la vez**. El anfitrión guarda el personaje del invitado y se lo devuelve, así que lo que consigas en su partida se queda en tu personaje.
- En Android, mientras hospedas, no salgas de la app ni apagues la pantalla: Android la suspende y los demás se desconectan.

Protocolo y detalles técnicos: [docs/MULTIJUGADOR.md](docs/MULTIJUGADOR.md).

## Compilar desde el código

- **Linux (AppImage):** `dm/linux/tools/build_appimage.sh` (ver [dm/linux/README.es.md](dm/linux/README.es.md)). El instalador todo en uno se genera con `dm/linux/tools/make_installer.sh`.
- **Android (APK):** `gradle -p dm/android :app:assembleDebug` con el SDK 36 y el NDK 29 (ver [dm/android/README.md](dm/android/README.md)). Para que el APK pueda preparar el juego en el teléfono, añade `-PdmPythonRuntime=<carpeta>` (Python 3.14 para Android y sus paquetes, con `dm/android/python/build_runtime.sh`) y `-PdmShaderXlate=<carpeta>` (traductor de sombreadores, con `dm/android/shaders/build_xlate.sh android`).

Algunas herramientas compartidas por Linux y Android (generador del overlay, controles táctiles) siguen en `dm/ios/` por herencia del proyecto original. Ya no hay código de la app de iOS; solo se ha mantenido el nombre de la carpeta.

## Créditos

- **El port para móviles original de [jhaizhou-ops](https://github.com/jhaizhou-ops)** y sus colaboradores (MIT): la capa de compatibilidad, el host, los controles, los modos de juego y casi todo lo que hace funcionar este proyecto. Entre ellos, **@yyan160** (port de Android), **@biglawine** (motor NVN→Vulkan) y **@vickwv**.
- **Rakanishu** de **N1v0k** (MIT): transfiguración con tintes, desengarzado, comparación de objetos y el constructor del juego en el teléfono para Android (lector de `.nsp`, Python para Android y ejecutor de pasos).
- Software de terceros incluido o usado: Ryujinx (traductor de shaders, MIT), deko3d (zlib), nvn.h (MIT), libdeflate (MIT), bcdec (MIT/Unlicense), FLIP (BSD-3), Capstone, Unicorn, hactool y el resto que se lista en [docs/DEPENDENCIES.md](docs/DEPENDENCIES.md).
- El icono parte del del proyecto original, con el texto en la tipografía Cinzel (SIL Open Font License).
- Port de Linux, migración a la 1.0.35, multijugador y launcher de Android: **RedVorteX-TV** ([canal de YouTube](https://youtube.com/@redvortex-tv)).

## Aviso legal

**Necesitas tener el juego, incluida la expansión Reign of the Warlock.** VorteX Inferno es un proyecto independiente y sin ánimo de lucro. No está afiliado, patrocinado ni respaldado por Blizzard Entertainment ni por Nintendo. Diablo y Blizzard Entertainment son marcas de Blizzard Entertainment, Inc.; Nintendo Switch es una marca de Nintendo.

Este repositorio, la AppImage y el APK no contienen archivos del juego ni claves, y no enlazan a ninguna descarga de ellos. Úsalo solo con una copia que sea tuya y con claves sacadas de tu propia consola. El paquete que generas contiene contenido del juego: no lo compartas.

## Licencia

MIT, como el proyecto original. Ver [LICENSE](LICENSE).
