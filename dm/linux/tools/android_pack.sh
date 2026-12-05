#!/bin/bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
# =====================================================================================
#  VorteX Inferno — paquete del juego para Android, hecho en la Odin (ArmadaOS) desde tu instalación de Linux
#
#  Uso (desde la raíz del repositorio, o con este script dentro de él):
#      bash dm/linux/tools/android_pack.sh [destino]
#
#  El paquete de Android es el mismo que el de Linux salvo el programa del juego reescrito (out/): este script
#  reescribe main y sdk para Android con TUS archivos (~/dm-work/data/switch/3.4.95035/Update) y lo junta con los
#  shaders, el overlay y las tablas del paquete de Linux que ya tienes instalado. No se compila nada más.
#
#  Deja en [destino] (por defecto la tarjeta SD si hay una montada, si no ~/VorteX-Inferno-Android):
#      VorteX Inferno/android/   el paquete de importación (lo importa la app al abrirla)
#      VorteX Inferno/data/      tus archivos del juego (RomFS/data, ~9 GB)
#  En Android, copia la carpeta «VorteX Inferno» entera a Download/ (Download/VorteX Inferno/...), instala el APK y ábrelo.
#
#  Requisitos: haber instalado antes VorteX Inferno para Linux con ESTA misma versión del código (el paquete de Linux
#  y el APK tienen que ser de la misma versión), y python3 con lz4 y capstone (el contenedor «vortex-inferno» del instalador los trae).
#  Nada del juego sale de tu consola: solo se copia a donde tú le digas. El paquete contiene contenido del juego: no lo compartas.
# =====================================================================================
set -uo pipefail
say() { echo "==> $*"; }
die() { echo "  ✘ $*" >&2; exit 1; }
HERE=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd); REPO=$(cd "$HERE/../../.." && pwd)
[ -f "$REPO/dm/tools/patch_nso.py" ] || die "no encuentro el código (dm/tools/patch_nso.py) junto a este script"
P=$(head -1 "$REPO/dm/PRODUCT" | tr -d '\r\n ')

# Dependencias: si faltan y existe el contenedor del instalador, volver a lanzarse dentro
if ! python3 -c "import lz4, capstone" 2>/dev/null; then
  for BOX in vortex-inferno d2r; do   # contenedor del instalador (d2r = nombre de versiones anteriores) | installer container (d2r = older name)
    if [ -z "${VORTEX_IN_BOX:-}" ] && command -v distrobox >/dev/null && distrobox list 2>/dev/null | grep -qw "$BOX"; then
      exec distrobox enter "$BOX" -- env VORTEX_IN_BOX=1 bash "${BASH_SOURCE[0]}" "$@"
    elif [ -z "${VORTEX_IN_BOX:-}" ] && command -v toolbox >/dev/null && toolbox list -c 2>/dev/null | grep -qw "$BOX"; then
      exec toolbox run -c "$BOX" env VORTEX_IN_BOX=1 bash "${BASH_SOURCE[0]}" "$@"
    fi
  done
  die "faltan módulos de Python (lz4, capstone): python3 -m pip install --user lz4 capstone"
fi

GAME=${DM_ROOT:-$HOME/dm-work}/data/switch/3.4.95035/Update
[ -f "$GAME/ExeFS/main" ] && [ -f "$GAME/RomFS/data/.build.config" ] || die "no están tus archivos del juego 1.0.35 en $GAME (instala antes VorteX Inferno para Linux)"

# Paquete de Linux instalado (con la misma versión del código que este script)
LP=""
CFGH=$(sed -n 's/^DM_HOME=//p' "$HOME/.config/vortex-inferno/ubicacion" "$HOME/.config/d2r-mobile/ubicacion" 2>/dev/null | head -1)   # donde lo dejó el instalador | where the installer put it
for c in "${CFGH:-/nonexistent}/dm" "$HOME/Games/VorteX-Inferno/VorteX Inferno/dm" /run/media/"$USER"/*/VorteX-Inferno/"VorteX Inferno"/dm \
         "$HOME/Games/D2R/D2R Vortex/dm" "$HOME/Games/D2R/D2R Mobile/dm" /run/media/"$USER"/*/D2R/"D2R Vortex"/dm /run/media/"$USER"/*/D2R/"D2R Mobile"/dm; do
  [ -f "$c/pack_info.txt" ] && { LP=$c; break; }
done
[ -n "$LP" ] || die "no encuentro el paquete de Linux (…/VorteX Inferno/dm/pack_info.txt). Instala antes VorteX Inferno para Linux"
lp=$(sed -n 's/^PRODUCT=//p' "$LP/pack_info.txt" | tr -d '\r ')
[ "$lp" = "$P" ] || die "el paquete de Linux es de la versión $lp y este código es $P: reinstala la de Linux con esta versión"
for x in shaders overlay derived.tsv; do [ -e "$LP/$x" ] || die "al paquete de Linux le falta $x ($LP)"; done
# El overlay tiene que ser de este mismo código (el APK lo comprueba al arrancar)
want=$(cd "$REPO" && python3 dm/ios/tools/overlay_contract.py --repo-root "$REPO" --header /tmp/vortex-ov.h >/dev/null 2>&1 && sed -n 's/.*DM_OVERLAY_SOURCE_SHA256 "\([0-9a-f]*\)".*/\1/p' /tmp/vortex-ov.h)
have=$(head -1 "$LP/overlay/overlay.manifest" | awk '{print $2}')
[ -z "$want" ] || [ "$want" = "$have" ] || die "el overlay del paquete de Linux no es de este código (reinstala la versión de Linux de este mismo commit)"
say "Paquete de Linux: $LP ($lp)"

# Destino
DST=${1:-}
if [ -z "$DST" ]; then
  for m in /run/media/"$USER"/*; do [ -d "$m" ] && [ -w "$m" ] && { DST=$m/VorteX-Inferno-Android; break; }; done
  [ -n "$DST" ] || DST=$HOME/VorteX-Inferno-Android
fi
OUTD="$DST/VorteX Inferno"; mkdir -p "$OUTD" || die "no puedo escribir en $DST"
need=$(( $(du -sk "$GAME/RomFS/data" | cut -f1) + $(du -sk "$LP" | cut -f1) ))
free=$(df -Pk "$DST" | awk 'NR==2{print $4}')
[ "$free" -gt "$need" ] || die "no hay sitio en $DST: hacen falta $((need / 1048576 + 1)) GB"
say "Destino: $OUTD"

# 1. Reescribir el juego para Android
OUT=${DM_ROOT:-$HOME/dm-work}/build/cache/dm/out/$P-android; mkdir -p "$OUT"
for m in main sdk; do
  say "Reescribiendo $m para Android"
  (cd "$REPO/dm/tools" && DM_TARGET=android DM_RULESET=touch-run-v4 python3 patch_nso.py "$GAME/ExeFS/$m" "$OUT" "$m" > "$OUT/$m.patch.log" 2>&1) \
    || { tail -5 "$OUT/$m.patch.log"; die "falló la reescritura de $m (registro: $OUT/$m.patch.log)"; }
  [ -f "$OUT/$m.patched.bin" ] && [ -f "$OUT/$m.gates.tsv" ] || die "la reescritura de $m no dejó sus archivos"
done

# 2. Montar el paquete de importación: out/ de Android + lo demás del de Linux
A="$OUTD/android"; rm -rf "$A.part"; mkdir -p "$A.part/out"
for f in "$OUT"/*; do case "$f" in *.log) ;; *) cp -f "$f" "$A.part/out/" ;; esac; done
say "Copiando shaders, overlay y tablas"
cp -r "$LP/shaders" "$LP/overlay" "$A.part/" || die "no se pudo copiar"
[ -d "$LP/overlay_variants" ] && cp -r "$LP/overlay_variants" "$A.part/"
cp "$LP/derived.tsv" "$A.part/"
printf 'PRODUCT=%s\nTARGET=android\nMADE=%s\n' "$P" "$(date +%Y-%m-%dT%H:%M:%S)" > "$A.part/pack_info.txt"
rm -rf "$A"; mv "$A.part" "$A"

# 3. Tus archivos del juego (RomFS/data)
say "Copiando tus archivos del juego (~$(du -sh "$GAME/RomFS/data" | cut -f1); tarda unos minutos)"
mkdir -p "$OUTD/data"
cp -rL --preserve=timestamps "$GAME/RomFS/data/." "$OUTD/data/" || die "no se pudieron copiar los archivos del juego"
echo
echo "  ✔ Listo: $OUTD"
echo "    En Android: copia la carpeta «VorteX Inferno» entera dentro de Download (queda Download/VorteX Inferno/…),"
echo "    instala VorteX-Inferno-android.apk, ábrelo y dale permiso de acceso a archivos. La primera vez importa el paquete (un par de minutos)."
echo "    Después de importarlo puedes borrar Download/VorteX Inferno/android para recuperar espacio."
