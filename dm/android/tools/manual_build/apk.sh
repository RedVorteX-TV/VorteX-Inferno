#!/bin/bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
# Empaqueta el APK sin Gradle (Maven Central no es accesible desde aquí): aapt2 + javac + d8 + apksigner, como Gradle
set -e
: "${ANDROID_HOME:?}" "${KIT:?}"
SDK=$ANDROID_HOME; BT=$SDK/build-tools/36.0.0; AJ=$SDK/platforms/android-36/android.jar
SRC=$(cd "$(dirname "$0")/../../../.." && pwd); A=$SRC/dm/android/app; O=${OUT:-$KIT/out}; W=$O/apk; NB=$O/native; LIB=$NB/libdm.so
APPID=tv.redvortex.inferno; VCODE=${VCODE:?pon VCODE mayor que el del último APK}; VNAME=${VNAME:-$(sed -n 's/^#define DM_VORTEX_VERSION "\([^"]*\)".*/\1/p' "$(cd "$(dirname "$0")/../../../.." && pwd)/dm/host/dm_vortex_version.h")}
PRODUCT=$(head -1 $SRC/dm/PRODUCT | tr -d '\r\n ')
VVER=$(sed -n 's/^#define DM_VORTEX_VERSION "\([^"]*\)".*/\1/p' $SRC/dm/host/dm_vortex_version.h); VPROTO=$(sed -n 's/^#define DM_NET_PROTO \([0-9]*\).*/\1/p' $SRC/dm/host/dm_vortex_version.h)
[ -n "$VVER" ] && [ -n "$VPROTO" ] || { echo "no DM_VORTEX_VERSION"; exit 1; }
# Publicable por defecto (no depurable); DEBUGGABLE=1 solo para pruebas (run-as) | release by default; DEBUGGABLE=1 for testing only
if [ "${DEBUGGABLE:-0}" = 1 ]; then DBG=true; BTYPE=debug; DBGATTR='android:debuggable="true" '; else DBG=false; BTYPE=release; DBGATTR=; fi
PYRT=$KIT/pyrt; XL=$KIT/xlate
rm -rf $W && mkdir -p $W/assets && python3 $SRC/dm/android/python/pack_assets.py $SRC $PYRT $W/assets/py && mkdir -p $W/assets/licenses && cp -r $PYRT/licenses/* $XL/licenses/* $W/assets/licenses/ && cp $SRC/LICENSE $W/assets/licenses/VorteX-Inferno-LICENSE.txt && mkdir -p $W/res-gen/mipmap-nodpi $W/compiled $W/gen $W/classes $W/dex $W/stage/lib/arm64-v8a
python3 $SRC/dm/android/tools/fetch_panvk.py $W/assets $KIT/cache
python3 $SRC/dm/android/tools/gen_strings.py --output $W/res-gen
cp $SRC/dm/branding/vortex-inferno-1024.png $W/res-gen/mipmap-nodpi/ic_launcher.png
# Manifiesto como lo deja Gradle: paquete = namespace (para R), ${applicationId}, versiones, sdk
sed -e "s|<manifest xmlns:android=\"http://schemas.android.com/apk/res/android\">|<manifest xmlns:android=\"http://schemas.android.com/apk/res/android\" package=\"tv.redvortex.inferno\" android:versionCode=\"$VCODE\" android:versionName=\"$VNAME\">\n    <uses-sdk android:minSdkVersion=\"31\" android:targetSdkVersion=\"36\" />|" \
    -e "s|\${applicationId}|$APPID|g" -e "s|<application|<application ${DBGATTR}android:extractNativeLibs=\"true\"|" $A/src/main/AndroidManifest.xml > $W/AndroidManifest.xml
$BT/aapt2 compile --dir $A/src/main/res -o $W/compiled/main.zip
$BT/aapt2 compile --dir $W/res-gen -o $W/compiled/gen.zip
$BT/aapt2 link -I $AJ --manifest $W/AndroidManifest.xml -o $W/base.apk --java $W/gen --rename-manifest-package $APPID --custom-package tv.redvortex.inferno \
    -R $W/compiled/main.zip -R $W/compiled/gen.zip --auto-add-overlay -A $W/assets
mkdir -p $W/gen/tv/redvortex/inferno
cat > $W/gen/tv/redvortex/inferno/BuildConfig.java <<J
package tv.redvortex.inferno;
public final class BuildConfig {
  public static final boolean DEBUG = $DBG;
  public static final String APPLICATION_ID = "$APPID";
  public static final String BUILD_TYPE = "$BTYPE";
  public static final int VERSION_CODE = $VCODE;
  public static final String VERSION_NAME = "$VNAME";
  public static final String DM_PRODUCT = "$PRODUCT";
  public static final String DM_VORTEX_VERSION = "$VVER";
  public static final int DM_NET_PROTO = $VPROTO;
}
J
javac -encoding UTF-8 -source 17 -target 17 -nowarn -classpath $AJ -d $W/classes $(find $A/src/main/java $W/gen -name '*.java') 2>&1 | grep -v '^Picked up' | grep -v 'warning: \[options\]' || true
[ -n "$(find $W/classes -name 'LauncherActivity.class')" ] || { echo "javac failed"; exit 1; }
$BT/d8 --min-api 31 --lib $AJ --output $W/dex $(find $W/classes -name '*.class')
cp $LIB $NB/libpackbuild.so $NB/libdeswizzle.so $NB/libdmsh_shaders.so $NB/libhook_impl.so $NB/libmain_hook.so $NB/libfile_redirect_hook.so $NB/libgsl_alloc_hook.so $PYRT/jni/arm64-v8a/*.so $XL/jni/arm64-v8a/*.so $W/stage/lib/arm64-v8a/
for f in libdm.so libpackbuild.so libdeswizzle.so libdmsh_shaders.so libhook_impl.so libmain_hook.so libfile_redirect_hook.so libgsl_alloc_hook.so; do $SDK/ndk/29.0.14206865/toolchains/llvm/prebuilt/linux-x86_64/bin/llvm-strip --strip-debug $W/stage/lib/arm64-v8a/$f; done
cp $W/base.apk $W/unsigned.apk
(cd $W/dex && zip -q -X ../unsigned.apk classes.dex)
(cd $W/stage && zip -q -X -9 ../unsigned.apk lib/arm64-v8a/*.so)
$BT/zipalign -f -P 16 4 $W/unsigned.apk $W/aligned.apk
KS=$KIT/debug.keystore
[ -f $KS ] || { echo "falta $KS (usa la de siempre: si cambia, el APK no se instala encima)"; exit 1; }; false && keytool -genkeypair -keystore $KS -storepass android -keypass android -alias androiddebugkey -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=VorteX Inferno debug" 2>/dev/null
$BT/apksigner sign --ks $KS --ks-pass pass:android --key-pass pass:android --out $W/VorteX-Inferno-android.apk $W/aligned.apk
$BT/apksigner verify $W/VorteX-Inferno-android.apk && ls -la $W/VorteX-Inferno-android.apk
