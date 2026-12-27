# Compilar el APK sin Gradle

Para entornos sin acceso a Maven Central (p. ej. la nube de Claude): mismas piezas que `gradle :app:assembleDebug`, a mano.

Necesita:
- Android SDK en `$ANDROID_HOME`: build-tools 36.0.0, platforms/android-36, ndk 29.0.14206865, cmake 3.31.6. Se descargan de dl.google.com.
- JDK 17 o superior.
- Un **kit** (`$KIT`), que no va en el repo:
  - `pyrt/`: salida de `dm/android/python/build_runtime.sh`.
  - `xlate/`: salida de `dm/android/shaders/build_xlate.sh android`.
  - `build-gen/`: cabeceras sustitutas de `shell_stubs.py`. Solo tienen recuentos; el contenido va en `derived.tsv`.
  - `debug.keystore`: **la misma de siempre** (desde la compilación 20408, `CN=VorteX Inferno, O=RedVorteX-TV`, la que va en el kit). Si cambia, el APK no se instala encima y el jugador tendría que desinstalar.

```
KIT=/ruta/al/kit ANDROID_HOME=/ruta/sdk bash native.sh
KIT=/ruta/al/kit ANDROID_HOME=/ruta/sdk VCODE=20426 bash apk.sh   # VCODE siempre mayor que el anterior
```
El APK sale en modo release (no depurable). Para pruebas con `run-as`: `DEBUGGABLE=1`.

Salida: `$OUT/VorteX-Inferno-android.apk` (por defecto `OUT=$KIT/out`).
