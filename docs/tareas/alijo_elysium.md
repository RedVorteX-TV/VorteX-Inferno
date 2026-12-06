# Tarea para la sesión de la Odin — alijo compartido separado para personajes Elysium

Fecha: 2026-12-06 · Desde: sesión del PC (Android) · Pedido por Adrián · Plataforma de trabajo: **Linux en la Odin** (se necesita el juego en marcha); cuando funcione, la sesión del PC lo lleva a Android.

## Lo que pide Adrián

Que los personajes **Elysium** y los **normales** no compartan el alijo compartido. Ahora mismo lo comparten: lo que se consigue con el botín aumentado de Elysium se puede pasar a un personaje normal, y el regalo de bienvenida de Elysium (oro y Pruebas de Absolución) también llega a los normales.

## Cómo está ahora (revisado en el código, commit `7dc7e5c`)

- **Nombre del alijo compartido.** El juego lo elige solo por **tipo de partida + extremo**, en `main+0x2ce1e8` (byte de modo `main+0x212ec48`: 3 = Reign of the Warlock, 2 = Lord of Destruction; estado del personaje `main+0x212e8d5` bit 2 = hardcore):
  `ModernSharedStashSoftCoreV2`, `ModernSharedStashHardCoreV2`, `SharedStashSoftCoreV2`, `SharedStashHardCoreV2` (carpeta + `.d2i` con el mismo nombre). Nuestra copia de esa regla es `vault_name()` / `dm_stash_name()` en `dm/host/dm_vault.c`.
- **Elysium** no es un tipo de partida del juego. Es una lista de nombres de personaje en `sw_elysium.txt` (raíz del directorio de trabajo del guardado, ver `dm/host/dm_elysium.c`); `dm_elysium_active()` dice si la partida actual es de un Elysium. Al entrar se cambian en memoria las tablas de botín y al salir se restauran.
- **Crónicas** (`dm/host/dm_vault.c`): su archivo es `<nombre del alijo compartido>.swvault`, así que también son comunes entre Elysium y normales.
- **Regalo al crear un Elysium** (`dm_elysium_stash_step`, `dm/host/dm_elysium.c`, comentario desde la línea ~242): rellena el alijo compartido hasta 2,5 M de oro y 2 Pruebas de Absolución, con la lista de pendientes `dm_stash_topup.txt` y copia de seguridad previa en `stash_backup/`.
- **Otros que usan el nombre del alijo:** `dm/host/dm_pages.c` (comprobación de las páginas del alijo personal) y `dm/host/dm_cloudmerge.c` (fusión de iCloud, que en Linux/Android no se usa, pero que sigue `dm_stash_name`).
- **No afectados:** el alijo personal de varias páginas (`<personaje>/<personaje>.swpage`) y la bolsa (`.swpouch`) ya son por personaje.
- **Dato importante del código** (comentario de `dm_elysium.c`): «el juego lee el archivo del alijo compartido al arrancar y no lo vuelve a leer». Hay que **confirmarlo**, porque decide la forma de hacerlo.

## Plan propuesto

1. **Averiguar cuándo se lee el `.d2i`.** Registrar en `hle_fs.c` cada apertura y lectura de `*SharedStash*.d2i` y `*.swvault`, con la hora y en qué pantalla está el juego (menú, selección de personaje, entrando en partida). Probar: arrancar → personaje normal → salir al menú → personaje Elysium. ¿Se vuelve a leer al entrar en cada partida, o solo una vez al arrancar?
2. **Separar por nombre.** Un personaje **normal** usa otro nombre de alijo, por ejemplo `NormalModernSharedStashSoftCoreV2` (uno por cada una de las 4 combinaciones); los Elysium siguen con los nombres de siempre (ver decisiones):
   - redirigir en la capa de archivos (`hle_fs.c`) la ruta que pide el juego, según si el personaje **elegido** es normal (no está en `sw_elysium.txt`) (hace falta saberlo antes de que el juego lea: en la selección de personaje, no al entrar en partida);
   - que `vault_name()` / `dm_stash_name()` devuelvan ese mismo nombre, para que las Crónicas (`.swvault`) y `dm_pages.c` también se separen;
   - si el juego solo lee el alijo al arrancar (paso 1), hará falta forzar una relectura al cambiar entre un personaje normal y uno Elysium, o cambiar el contenido en memoria: es la parte difícil y lo que hay que investigar con el juego en marcha.
3. **Regalo de bienvenida:** que se aplique solo al alijo Elysium (y nunca al nuevo de los normales).
4. **Guardado:** el alijo compartido solo se escribe en el guardado automático del juego (ver `dm_elysium.c`). Comprobar que cada alijo se guarda en su archivo y que, al cambiar de personaje, nunca se escribe el contenido de uno en el archivo del otro.
5. **Copia de seguridad** de los cuatro `.d2i` y los `.swvault` antes de la primera separación (como ya hace `stash_backup/`).

## Decisiones que hay que preguntar a Adrián antes de programar

- ~~¿Para qué lado se queda el alijo actual?~~ **Decidido por Adrián (6 dic): el alijo actual se queda para los personajes Elysium** (todos sus personajes son Elysium; ahí tiene sus runas y demás). **Los normales empiezan con un alijo nuevo vacío.** No se copia nada a los dos lados.
  - Recomendación para hacerlo sin tocar sus archivos: los Elysium siguen usando los nombres actuales (`ModernSharedStashSoftCoreV2`…, y sus `.swvault`), y lo **nuevo** son los nombres para los normales (por ejemplo `NormalModernSharedStashSoftCoreV2`…). Así no hay que mover ni renombrar nada de lo que ya existe. Si eliges otro esquema, explícale por qué.
  - Ojo con `stash_seed` (`hle_fs.c`, preajuste de 2,5 M de oro cuando falta el archivo) y con el regalo de bienvenida: no deben llenar el alijo nuevo de los normales. Los normales empiezan vacíos, como en el juego original.
- **Multijugador:** comprobar qué alijo ve un invitado Elysium en la partida de un anfitrión normal y al revés (el anfitrión crea la partida con sus tablas).

## Pruebas imprescindibles

**Proteger los guardados de Adrián:**
- Antes de nada, **copia de seguridad completa** de su carpeta de guardados (los personajes, los cuatro `.d2i`, los `.swvault`, `sw_elysium.txt`, etc.), con fecha, fuera de la carpeta del juego. Comprobarla con `sha256sum` y decirle dónde está.
- **Las pruebas, con personajes que crees tú** (por ejemplo `PruebaNormal`, `PruebaElysium`, y uno extremo de cada), no con los de Adrián. Mejor aún si se puede usar un directorio de guardado aparte solo para las pruebas. No mover, editar ni borrar sus personajes.
- Para comprobar el reparto, guarda objetos reconocibles en el alijo de cada personaje de prueba (oro, una gema o una runa baja) y comprueba que el otro no los ve.
- Al terminar, borrar los personajes de prueba y sus archivos (o decirle a Adrián cuáles son para que los borre él), y comprobar que sus guardados siguen exactamente igual que en la copia, salvo el cambio pactado.
- Solo cuando todo funcione con los de prueba, y con su permiso, aplicarlo a sus guardados de verdad.

- Normal → menú → Elysium → menú → normal: cada uno ve **solo** su alijo y sus Crónicas, y no se pierde ni se duplica nada (comparar los `.d2i` / `.swvault` antes y después con `sha256sum`).
- Cerrar el juego en mitad de la partida (o con un cierre forzado) y volver a entrar: nada perdido.
- Crear un Elysium nuevo: el regalo va solo a su alijo.
- Hardcore y softcore por separado, y personajes de Lord of Destruction (sin Reign of the Warlock).
- Rehacer el paquete y actualizar no deben tocar los alijos.

## Al terminar

- Dejar en este mismo archivo (o en `docs/tareas/alijo_elysium_hecho.md`) qué se ha hecho, los commits y qué hay que llevar a Android. Android comparte `dm/host`, así que probablemente solo haga falta recompilar y probar en la Thor.
- Recordatorios: no subir `DM_VORTEX_VERSION` sin hablarlo con Adrián; sin rastro de las siglas del juego; los archivos nuevos solo nuestros llevan la cabecera SPDX + copyright de RedVorteX-TV.
