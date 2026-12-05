#!/bin/bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
# Publica una release de VorteX Inferno en GitHub: la que la AppImage (y el APK de Android) buscan al abrirse para avisar de la versión nueva.
# Publishes a VorteX Inferno release on GitHub: the one the AppImage (and the Android APK) look for on start to announce a new version.
#   publish_release.sh <AppImage> [más archivos, p. ej. el .apk de Android]        (notas: NOTES="…")
# - La etiqueta es v<DM_VORTEX_VERSION> (dm/host/dm_vortex_version.h): súbela antes de publicar; GitHub se niega si ya existe.
# - La AppImage tiene que llevar dentro su instalador (build_appimage.sh --runsh <make_installer.sh>): al actualizar, el lanzador
#   descarga solo la AppImage y ejecuta el instalador que va dentro. No hace falta subir el run.sh aparte.
# - Linux y Android en la MISMA release y compilados del mismo commit (el multijugador exige la misma versión).
# - Nombres en la release: vortex-inferno-<código>-aarch64.AppImage (el que hace build_appimage.sh) y VorteX-Inferno-android.apk (el .apk se
#   sube con ese nombre aunque el tuyo se llame de otra forma). Los launchers buscan el primer *.AppImage y el primer *.apk.
# - Usa `gh` si está y tiene sesión; si no, la API con GITHUB_TOKEN (permiso «Contents: write» sobre el repositorio).
# - VORTEX_REPO=dueño/repo para publicar en otro (D2R_REPO, el nombre anterior, también vale).
# - Tag = v<DM_VORTEX_VERSION>; the AppImage must carry its installer (--runsh); uses gh, or the API with GITHUB_TOKEN.
set -euo pipefail
REPO=${VORTEX_REPO:-${D2R_REPO:-RedVorteX-TV/VorteX-Inferno}}
HERE=$(cd "$(dirname "$0")" && pwd); ROOT=$(cd "$HERE/../../.." && pwd)
[ $# -ge 1 ] || { sed -n '2,11p' "$0"; exit 2; }
AI=$1; shift; EXTRA=("$@"); NOTES=${NOTES:-}
[ -f "$AI" ] || { echo "no existe $AI" >&2; exit 1; }
case "${AI##*/}" in vortex-inferno-*-aarch64.AppImage) ;; *) echo "el primer archivo tiene que ser la AppImage vortex-inferno-<código>-aarch64.AppImage" >&2; exit 1;; esac
for f in "${EXTRA[@]}"; do [ -f "$f" ] || { echo "no existe $f" >&2; exit 1; }; done
# el .apk se sube como VorteX-Inferno-android.apk | the .apk is uploaded as VorteX-Inferno-android.apk
TMPD=$(mktemp -d); trap 'rm -rf "$TMPD"' EXIT
for i in "${!EXTRA[@]}"; do
  case "${EXTRA[$i]}" in *.apk|*.APK) [ "${EXTRA[$i]##*/}" = VorteX-Inferno-android.apk ] || { ln -s "$(readlink -f "${EXTRA[$i]}")" "$TMPD/VorteX-Inferno-android.apk"; EXTRA[$i]=$TMPD/VorteX-Inferno-android.apk; };; esac
done
# ¿lleva su instalador? (si hay unsquashfs; la imagen squashfs empieza tras el runtime ELF) | does it carry its installer?
if command -v unsquashfs > /dev/null; then
  OFF=$(python3 -c 'import sys; d=open(sys.argv[1],"rb").read(); i=d.find(b"hsqs",4096); print(i)' "$AI")
  if [ "$OFF" -gt 0 ] && unsquashfs -o "$OFF" -l "$AI" 2> /dev/null | grep -q 'usr/share/vortex-inferno/run.sh$'; then echo "  ✓ la AppImage lleva su instalador"
  else echo "la AppImage NO lleva su instalador: constrúyela con build_appimage.sh --runsh <run_1035.sh>" >&2; exit 1; fi
else echo "  (sin unsquashfs: no compruebo que la AppImage lleve su instalador)"; fi
VER=$(sed -n 's/^#define DM_VORTEX_VERSION "\(.*\)".*/\1/p' "$ROOT/dm/host/dm_vortex_version.h"); TAG=v$VER
[ -n "$NOTES" ] || NOTES="VorteX Inferno $VER. Linux: la AppImage avisa sola de las versiones nuevas y se actualiza desde el lanzador. Android: instala el .apk."
echo "Publico $TAG en $REPO: $(basename "$AI")${EXTRA:+ ${EXTRA[*]##*/}}"
if command -v gh > /dev/null && gh auth status > /dev/null 2>&1; then
  gh release create "$TAG" --repo "$REPO" --title "VorteX Inferno $VER" --notes "$NOTES" "$AI" "${EXTRA[@]}"
else
  [ -n "${GITHUB_TOKEN:-}" ] || { echo "sin gh con sesión ni GITHUB_TOKEN" >&2; exit 1; }
  H=(-H "Authorization: Bearer $GITHUB_TOKEN" -H "Accept: application/vnd.github+json")
  BODY=$(python3 -c 'import json,sys; print(json.dumps({"tag_name":sys.argv[1],"name":"VorteX Inferno "+sys.argv[2],"body":sys.argv[3],"target_commitish":sys.argv[4]}))' "$TAG" "$VER" "$NOTES" "$(git -C "$ROOT" rev-parse HEAD)")
  R=$(curl -fsS "${H[@]}" -d "$BODY" "https://api.github.com/repos/$REPO/releases") || { echo "GitHub rechazó crear la release (¿ya existe $TAG?)" >&2; exit 1; }
  UP=$(printf '%s' "$R" | python3 -c 'import json,sys; print(json.load(sys.stdin)["upload_url"].split("{")[0])')
  for f in "$AI" "${EXTRA[@]}"; do
    curl -fsS "${H[@]}" -H "Content-Type: application/octet-stream" --data-binary @"$f" "$UP?name=$(basename "$f")" > /dev/null && echo "  subido $(basename "$f")"
  done
fi
echo "Listo: https://github.com/$REPO/releases/tag/$TAG"
