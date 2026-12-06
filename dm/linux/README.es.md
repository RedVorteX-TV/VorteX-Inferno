# Port a Linux ARM64 (AppImage) — ArmadaOS y otras distros ARM64

English: [README.md](README.md)

Esta carpeta añade una tercera plataforma "tipo Android" al proyecto: **Linux ARM64 con glibc**, empaquetada como **AppImage**. El objetivo principal es **ArmadaOS** (Fedora bootc + Mesa) en portátiles Snapdragon como **AYN Odin 3 / Thor y Retroid Pocket Nova**, pero sirve en cualquier Linux ARM64 con Vulkan 1.1 y glibc ≥ 2.36.

Igual que en Android, la AppImage **no contiene nada del juego**. Tú generas un *paquete de importación* a partir de **tus propios archivos de la versión de Switch 3.4.95035** y lo copias junto a la AppImage.

> **Estado: experimental.** Compila y enlaza para aarch64 (`--no-undefined`). El arranque se ha probado bajo emulación: la sonda de ranuras TLS de glibc, la detección de rutas y las comprobaciones del paquete funcionan. **Todavía no se ha ejecutado con archivos reales del juego ni en un dispositivo real.** Si falla, lo primero que hay que mirar es `boot.log` (ver más abajo).

## Cómo funciona (resumen)

El código del juego (NSO de Switch) es ARM64 y se ejecuta de forma nativa. Lo único que cambia respecto a Android es la plataforma:

| Pieza | Android | Linux (este port) |
|---|---|---|
| Reescritura del juego (`patch_nso.py`) | `DM_TARGET=android`: base de ranura = `[tpidr_el0-8]` (bionic) | **`DM_TARGET=linux`**: base de ranura = `tpidr_el0` (glibc guarda las claves de `pthread` a un desplazamiento negativo fijo) |
| Cargador (`host/loader.c`) | Sondea la tabla de claves de bionic | **Sondea `struct pthread` de glibc** (desplazamiento medido y verificado al arrancar; claves creadas en un constructor para que queden < 32) |
| Ventana / entrada | Activity Java + JNI | **SDL2** (`main_linux.c`): X11, Wayland o gamescope; mandos, teclado, táctil |
| Presentación | `vulkan_present.cpp` (ANativeWindow) | **`vulkan_present_linux.cpp`**: mismo código, superficie con `SDL_Vulkan_CreateSurface` |
| Audio | AAudio | **SDL2 audio** (PipeWire / PulseAudio / ALSA) |
| Shaders, overlay, `derived.tsv` | paquete Android | **los mismos** (el paquete Linux solo cambia `out/`) |

Como la versión de Switch se juega con mando, en Linux se usa el **diseño de mando** por defecto (los portátiles ya traen mando integrado). El táctil sigue llegando al juego.

## Paso 1 — Generar el paquete de importación (en un PC con tus archivos)

Mismos requisitos que el paquete Android (Python 3.9+ con `pillow numpy lz4 capstone unicorn`, .NET SDK, `spirv-opt`/`spirv-val`/`glslc` del Vulkan SDK); la herramienta te dice qué falta.

```sh
python3 dm/tools/vortex_android.py --target linux <carpeta Update de Switch 3.4.95035> <salida>
```

Genera:

- `<salida>/linux/dm/` → **el paquete** (contenido del juego: no lo compartas).
- `<salida>/linux/build-gen/` → tablas sustitutas para compilar la AppImage (sin contenido del juego; solo tamaños de tabla).

Opcional pero muy recomendable — verificar la reescritura sin dispositivo (emulación con Unicorn):

```sh
OUT=~/dm-work/build/cache/dm/out/$(head -1 dm/PRODUCT)-linux      # o $DM_ROOT/... si lo cambiaste
for m in main sdk; do
  LLVM_BIN=/usr/bin python3 dm/verify/structck.py "$OUT" $m "<Update>/ExeFS/$m"   # estructura (necesita llvm-objdump)
  python3 dm/verify/equiv.py "$OUT" $m "<Update>/ExeFS/$m"                        # equivalencia instrucción a instrucción
done
```

Ambos deben terminar en `OK`. Si alguno da `FAIL`, no sigas: la reescritura para glibc tiene un problema.

## Paso 2 — Construir la AppImage

Elige una opción:

**A) Docker (Windows, macOS o cualquier Linux x86_64):**

```sh
dm/linux/docker/build.sh <salida>/linux/build-gen ./dist
```

**B) Debian / Ubuntu x86_64 (compilación cruzada con clang + lld):**

```sh
sudo apt install clang lld llvm cmake pkg-config python3 python3-pil squashfs-tools curl
dm/linux/tools/build_appimage.sh --gen <salida>/linux/build-gen --out ./dist
```

La primera vez descarga un *sysroot* ARM64 de Debian 12 (~90 MB) a `~/dm-work/build/cache/linux-sysroot`.

**C) Nativo en ARM64** (por ejemplo en el propio portátil con `distrobox create -i debian:bookworm`):

```sh
sudo apt install clang lld cmake pkg-config python3 python3-pil libsdl2-dev libvulkan-dev squashfs-tools curl file
dm/linux/tools/build_appimage.sh --gen <salida>/linux/build-gen --out ./dist
```

Resultado: `dist/vortex-inferno-<código>-aarch64.AppImage`. El script descarga el runtime de AppImage (`type2-runtime`, aarch64) desde GitHub; sin red, pásalo con `--runtime <archivo>`. Con `--appdir-only` solo genera la carpeta `AppDir` (y un `.tar.gz`).

## Paso 3 — Instalar en el portátil

Modo portátil (recomendado; todo junto, p. ej. en la SD):

```
vortex-inferno-<código>-aarch64.AppImage
VorteX Inferno/
  dm/      ← <salida>/linux/dm  (paquete de importación)
  data/    ← RomFS/data de tu Switch (los .data y .build.config)
```

Si no existe la carpeta `VorteX Inferno` junto a la AppImage, se usa la de `~/.config/vortex-inferno/ubicacion` o `~/Games/VorteX-Inferno/VorteX Inferno/` y, si no, `~/.local/share/vortex-inferno/` (misma estructura `dm/` + `data/`). También puedes fijarla con `DM_HOME=/ruta`. Ahí mismo se crean `save/` (partidas), `temp/`, `romfs/` (enlaces) y `boot.log`.

## Paso 4 — Jugar

- **Modo escritorio (KDE):** `chmod +x` a la AppImage y doble clic.
- **Modo juego (Steam/gamescope):** en modo escritorio abre Steam → *Añadir un juego que no es de Steam* → elige la AppImage. Si quieres variables, ponlas en *Opciones de lanzamiento*, p. ej. `DM_PAD_GLYPH=xbox %command%`.

### Launcher

Al abrir la AppImage sale una pantalla de opciones antes del juego: resolución (720p / 900p / 1080p), calidad 3D, límite de FPS (60 / 30), zona muerta de los sticks, iconos de botones, interfaz (mando / táctil) y pantalla completa o ventana. Se maneja con la cruceta o el stick, A, Start o la pantalla táctil, y recuerda lo elegido en `launcher.cfg` dentro de la carpeta de datos. Si desactivas «Mostrar al iniciar», mantén **Select** al abrir la AppImage para volver a verlo. `DM_NO_LAUNCHER=1` lo salta. Las variables puestas en las opciones de lanzamiento de Steam tienen prioridad sobre el launcher.

### Controles

Mando: por etiqueta, igual que en Android (el botón marcado A es A). Iconos de botones: Xbox por defecto, PlayStation si el mando es de Sony; `DM_PAD_GLYPH=switch|xbox|ps` lo fuerza.

Teclado (escritorio/pruebas): flechas = cruceta, WASD = stick izq., IJKL = stick der., Enter/Espacio = A, Esc/Retroceso = B, E = X, Q = Y, 1/3 = L/R, Z/C = ZL/ZR, P = +, Tab = −, F11 = pantalla completa. Ratón: clic izquierdo = un dedo.

Nombre de personaje: abre `kdialog` o `zenity` si existen; en modo juego (sin diálogo) usa el texto inicial o `DM_LINUX_NAME` (por defecto «Nephalem»).

### Variables de entorno

| Variable | Efecto |
|---|---|
| `DM_HOME` | Carpeta de datos (paquete, juego, partidas, log) |
| `DM_GAME_DATA` | Otra ubicación para `data/` (RomFS/data) |
| `DM_WINDOWED=1` | Ventana en vez de pantalla completa |
| `DM_PAD_GLYPH` | `switch` / `xbox` / `ps` |
| `DM_PAD_DEADZONE=<%>` | Zona muerta de los sticks (por defecto 15) |
| `DM_VOICE=auto\|es\|en` | Voces: como el texto (por defecto), español (si tus archivos las traen) o inglés |
| `DM_GAME_LANG=<n>` | Idioma del juego (texto y voces): 0 inglés, 2 español, 10 español latino, 12 portugués, 7 ruso, 5 coreano, 8 chino. Lo pone la opción «Idioma del juego» del launcher |
| `DM_LINUX_TOUCH=1` | Mantener el diseño táctil en vez del de mando |
| `DM_LINUX_NAME` / `DM_LINUX_NO_DIALOG=1` | Nombre por defecto / no abrir diálogos |
| `DM_VK_DEVICE=<n>` | Elegir GPU Vulkan (por defecto la primera real, nunca llvmpipe) |
| `DM_BUNDLED_SDL=1` | Usar la SDL2 incluida aunque el sistema tenga una |
| `DM_AUDIO=0` | Sin sonido |
| `DM_3D_SCALE`, `DM_ANDROID_RES`, `DM_NATIVE_RES=1` | Escala 3D y resolución (mismos nombres que Android) |
| `DM_LINUX_FOCUS_PAUSE=1` | Pausar al perder el foco |

Las mismas claves `DM_*` de Android se pueden poner, una por línea `CLAVE=valor`, en `dm/env` dentro de la carpeta de datos.

## Problemas

Mira `<carpeta de datos>/boot.log` (también sale por la terminal).

- *«pack_info TARGET=android»*: estás usando el paquete de Android; genera el de `--target linux`.
- *«PRODUCT=… esta AppImage = …»*: el paquete y la AppImage son de versiones distintas; regenera ambos con el mismo código.
- *«glibc 线程键号 ≥ 32»*: otra biblioteca reservó demasiadas claves de hilo antes que el juego (no debería pasar); avisa con el log.
- *Vulkan no se pudo iniciar*: comprueba `vulkaninfo --summary` (en Adreno debe salir el driver Turnip de Mesa).
- Sin sonido: prueba `DM_BUNDLED_SDL=1` o revisa PipeWire.

## Archivos

| Archivo | Qué hace |
|---|---|
| `main_linux.c` | Arranque: rutas, comprobación del paquete, valores por defecto (los de Android), ventana SDL, mandos/teclado/táctil, diálogos de texto |
| `front_linux.c` | `front.h` para Linux (derivado de `front_android.c`: pantalla completa real, resolución, rectángulo de vista) |
| `vulkan_present_linux.cpp/.h` | Presentación Vulkan (derivada de la de Android, superficie SDL) |
| `CMakeLists.txt`, `cmake/aarch64-linux-clang.cmake` | Compilación (nativa o cruzada) |
| `tools/build_appimage.sh`, `tools/make_sysroot.sh`, `docker/` | Construcción de la AppImage |
| `appimage/` | `AppRun` y `.desktop` |

Cambios fuera de esta carpeta: `tools/patch_nso.py` (objetivo `linux`), `tools/vortex_android.py` (`--target linux`), `host/loader.c` (ranuras glibc), `host/hle_audio.c` (SDL), `host/dm.h`, `host/dm_derived_rt.h`, `android/compat/` (glibc), `verify/structck.py` y `verify/equiv.py` (verifican el objetivo `linux`), y tres `#if` en `gfx/`.

## Preparar el juego desde la AppImage

Si la AppImage lleva dentro su `run.sh` (`build_appimage.sh --runsh`) y no encuentra paquete de importación, el launcher abre la pantalla **Preparar juego**: eliges con el mando el `.nsp` base, el de la actualización, el del **DLC Reign of the Warlock** y tu `prod.keys` (los busca en tu carpeta personal y en la SD), y ejecuta ese `run.sh` sin terminal mostrando su avance. Al acabar abre la AppImage instalada en `~/Games/VorteX-Inferno`. `DM_RUNSH=<ruta>` usa otro `run.sh` (pruebas).

**El DLC Reign of the Warlock es obligatorio.** En Switch es solo el pase de la expansión (un `.nsp` pequeño, título
`0100726014353001`; el contenido ya viene en el juego base), pero hace falta tenerlo: `run.sh` lo pide junto al juego y lo comprueba
por dentro con `dm/tools/nsp_ident.py` (lee las cabeceras con tu `header_key`), así que los `.nsp` pueden ir en cualquier orden
(`bash run.sh base.nsp update.nsp dlc.nsp prod.keys`). Queda apuntado en `~/dm-work/data/switch/3.4.95035/dlc-warlock.ok`; si el
juego ya estaba extraído de antes, no se vuelve a pedir (sin tus `.nsp` no se habría podido extraer) y se apunta como `PREVIA=1`.

**Al actualizar la AppImage** no se piden otra vez los archivos. Si el paquete del juego es de otra versión (cambia la huella del overlay, `DM_OVERLAY_SOURCE_SHA256`), el launcher lo detecta y rehace solo el paquete a partir del juego ya extraído (`prepare_ui` en modo 2), con el aviso «Versión nueva: se rehace el paquete del juego, sin pedir tus archivos».

El script de `run.sh` está en `dm/linux/tools/installer_head.sh`; `dm/linux/tools/make_installer.sh` lo arma con el código del
commit dentro, y `build_appimage.sh … --runsh <ese run.sh>` lo mete en la AppImage.

## Dónde se instala

`run.sh` pregunta la primera vez dónde instalar (memoria interna o una unidad montada en `/run/media`, `/media` o `/mnt`); `bash run.sh --destino` vuelve a preguntar y `--destino=<punto de montaje>|interna` lo dice directamente. Los datos del juego extraídos van siempre al destino (`<destino>/VorteX-Inferno/datos`, enlazado desde `~/dm-work/data`); el paquete y las partidas también si la unidad es ext4/btrfs/xfs/f2fs (`<destino>/VorteX-Inferno/VorteX Inferno`). La AppImage queda siempre en `~/Games/VorteX-Inferno`. Lo elegido se guarda en `~/.config/vortex-inferno/ubicacion` (la app lo lee para encontrar su carpeta). Al cambiar de destino se mueve lo que ya había, partidas incluidas. En el launcher, Select abre esta misma elección.


## Si vienes de D2R Mobile o D2R Vortex

Lo instalado con versiones anteriores se renombra solo la primera vez que abres la AppImage nueva (AppRun ejecuta `migrar_nombre.sh`; `run.sh` también): `~/Games/D2R` → `~/Games/VorteX-Inferno`, la carpeta `D2R Vortex` / `D2R Mobile` → `VorteX Inferno`, `<SD>/D2R` → `<SD>/VorteX-Inferno`, `~/.config/d2r-mobile` → `~/.config/vortex-inferno`, `~/d2r-build` → `~/vortex-inferno-build` y el contenedor `d2r` → `vortex-inferno`. Todo se renombra en su sitio (no se copia nada) y cada nombre viejo queda como enlace al nuevo, así que los accesos de Steam a `~/Games/D2R/d2r-vortex.AppImage` o `D2RMobile.AppImage` siguen funcionando. Antes se copian tus partidas a `~/.config/vortex-inferno/copias/` y al acabar se comprueba que están todas igual; el registro queda en `~/.config/vortex-inferno/migracion.log`.
## Exportar e importar partidas

En el launcher, **Y** (o P en el teclado) abre *Partidas*. **Exportar** copia la carpeta de partidas entera a `D2R Partidas/save-export/<fecha-hora>/` en la memoria interna o en la SD. **Importar** busca copias en tu carpeta personal y en la SD (exportadas aquí o en la versión de Android, o una carpeta suelta con personajes) y **añade** lo que falte: los personajes con el mismo nombre no se tocan, un alijo compartido que ya existe se fusiona al abrirlo en el juego y la lista de Elíseo se ajusta solo para los importados. Son las mismas reglas que `SaveTransfer.java` de Android (`dm/linux/save_transfer.c`), así que las copias valen entre Android y Linux.

## Mejoras traídas de Rakanishu

Desde la versión 8 del port (juego 1.0.35) vienen tres funciones de Rakanishu de N1v0k (licencia MIT, como este proyecto). Sus textos salen en el idioma elegido en el launcher (español, español de México, inglés, portugués de Brasil, ruso, coreano y chino; el resto, en inglés):

- **Transfiguración con tintes**: pestaña *Apariencia* en Charsi. Cambia el aspecto de un objeto equipado por el de otro de la misma clase que ya hayas tenido, y lo tiñe con una gema del inventario. Se paga en oro y se guarda con la partida. Se desbloquea en cada dificultad al devolverle a Charsi su martillo (misión «Herramientas del oficio», el Martillo Horádrico del acto 1).
- **Desengarzar**: Ral + pergamino de portal en el cubo, junto al objeto, vacía sus engarces sin destruir lo que tenían (si no cabe en el cubo, va al inventario).
- **Comparación de objetos**: el tooltip de un objeto muestra cómo cambian tus estadísticas (FCR, FHR, IAS, resistencias, vida, maná, habilidades, requisitos…) si te lo pones en lugar de lo que llevas. Con mando, **X** en el inventario fija o suelta la comparación. Se quitaron el simulador de combate y la recomendación de equipo de Rakanishu.

## Actualizaciones automáticas y publicar una versión

Misma convención que Android (`UpdateCheck.java`): al abrirse (aunque el lanzador esté oculto), la AppImage pregunta a GitHub por la
última release de `RedVorteX-TV/VorteX-Inferno` como mucho una vez cada 6 horas (8 s como mucho; sin internet arranca igual y lo
reintenta la próxima vez); el resultado se guarda en `~/.config/vortex-inferno/actualizacion` y el aviso sale al instante. Si su etiqueta `vX.Y.Z` es mayor que su
`DM_VORTEX_VERSION`, ofrece **Actualizar / Ahora no**. Actualizar descarga solo la AppImage (`*.AppImage`) de esa release a
`~/Games/VorteX-Inferno/.actualizacion/` y ejecuta el instalador que lleva dentro (no se publica aparte): rehace el
paquete si hace falta, lo comprueba, instala y abre la versión nueva (las partidas no se tocan). Si aún no se había comprobado el
DLC Reign of the Warlock, lo pide antes. Si la release no trae la AppImage, el botón abre su página en el navegador. Se desactiva con la opción «Actualizaciones: No» o `DM_NO_UPDATE=1`;
`DM_UPDATE_API=<url>` usa otra API (pruebas). Mientras el repositorio sea privado GitHub no enseña sus releases y no se ofrece nada.

Publicar (desde un árbol limpio, en el mismo commit):
1. Sube `DM_VORTEX_VERSION` en `dm/host/dm_vortex_version.h` y haz commit.
2. `dm/linux/tools/make_installer.sh run_1035.sh`
3. `dm/linux/tools/build_appimage.sh --gen <salida>/linux/build-gen --out dist --runsh run_1035.sh`
4. `dm/linux/tools/publish_release.sh dist/vortex-inferno-…-aarch64.AppImage [VorteX-Inferno-android.apk]` (la release lleva solo la AppImage y el APK) (con `gh` con sesión o `GITHUB_TOKEN`). El `.apk` en la misma release es el que avisa la app de Android.

La X del mando (o tocar la línea «YouTube: RedVorteX-TV» de la cabecera) abre el canal https://www.youtube.com/@RedVorteX-TV.
