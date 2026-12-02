#!/bin/bash
# Publica una release de D2R Vortex en GitHub: la que la AppImage busca al abrirse para actualizarse sola.
# Publishes a D2R Vortex release on GitHub: the one the AppImage looks for on start to update itself.
#   publish_release.sh <AppImage> <instalador run_*.sh> [más archivos, p. ej. el .apk de Android]   (notas: NOTES="…")
# El .apk en la misma release es el que avisa la app de Android (UpdateCheck.java); la AppImage usa el .sh y la AppImage.
# - La etiqueta es v<DM_VORTEX_VERSION> (dm/host/dm_vortex_version.h): súbela antes de publicar; se niega si ya existe.
# - El instalador y la AppImage tienen que ser del mismo commit (make_installer.sh y build_appimage.sh --runsh desde un árbol limpio):
#   el instalador solo acepta una AppImage de su misma versión.
# - Usa `gh` si está y tiene sesión; si no, la API con GITHUB_TOKEN (permiso «Contents: write» sobre el repositorio).
# - The tag is v<DM_VORTEX_VERSION>; installer and AppImage must come from the same commit; uses gh, or the API with GITHUB_TOKEN.
set -euo pipefail
REPO=${D2R_REPO:-RedVorteX-TV/D2R-VorteX}
HERE=$(cd "$(dirname "$0")" && pwd); ROOT=$(cd "$HERE/../../.." && pwd)
[ $# -ge 2 ] || { sed -n '2,10p' "$0"; exit 2; }
AI=$1 SH=$2; shift 2; EXTRA=("$@"); NOTES=${NOTES:-}
for f in "${EXTRA[@]}"; do [ -f "$f" ] || { echo "no existe $f" >&2; exit 1; }; done
[ -f "$AI" ] && [ -f "$SH" ] || { echo "no existen $AI / $SH" >&2; exit 1; }
case "$AI" in *-aarch64.AppImage) ;; *) echo "la AppImage tiene que llamarse *-aarch64.AppImage (así la reconoce el actualizador)" >&2; exit 1;; esac
case "$SH" in *.sh) ;; *) echo "el instalador tiene que acabar en .sh" >&2; exit 1;; esac
grep -aq '^__PAYLOAD_BELOW__$' "$SH" || { echo "$SH no es un instalador con código (make_installer.sh)" >&2; exit 1; }
VER=$(sed -n 's/^#define DM_VORTEX_VERSION "\(.*\)".*/\1/p' "$ROOT/dm/host/dm_vortex_version.h"); TAG=v$VER
[ -n "$NOTES" ] || NOTES="D2R Vortex $VER. La AppImage se actualiza sola al abrirla (opción «Actualizaciones»)."
echo "Publico $TAG en $REPO: $(basename "$AI"), $(basename "$SH")${EXTRA:+, ${EXTRA[*]##*/}}"
if command -v gh > /dev/null && gh auth status > /dev/null 2>&1; then
  gh release create "$TAG" --repo "$REPO" --title "D2R Vortex $VER" --notes "$NOTES" "$AI" "$SH" "${EXTRA[@]}"
else
  [ -n "${GITHUB_TOKEN:-}" ] || { echo "sin gh con sesión ni GITHUB_TOKEN" >&2; exit 1; }
  H=(-H "Authorization: Bearer $GITHUB_TOKEN" -H "Accept: application/vnd.github+json")
  BODY=$(python3 -c 'import json,sys; print(json.dumps({"tag_name":sys.argv[1],"name":"D2R Vortex "+sys.argv[2],"body":sys.argv[3],"target_commitish":sys.argv[4]}))' "$TAG" "$VER" "$NOTES" "$(git -C "$ROOT" rev-parse HEAD)")
  R=$(curl -fsS "${H[@]}" -d "$BODY" "https://api.github.com/repos/$REPO/releases") || { echo "GitHub rechazó crear la release (¿ya existe $TAG?)" >&2; exit 1; }
  UP=$(printf '%s' "$R" | python3 -c 'import json,sys; print(json.load(sys.stdin)["upload_url"].split("{")[0])')
  for f in "$AI" "$SH" "${EXTRA[@]}"; do
    curl -fsS "${H[@]}" -H "Content-Type: application/octet-stream" --data-binary @"$f" "$UP?name=$(basename "$f")" > /dev/null && echo "  subido $(basename "$f")"
  done
fi
echo "Listo: https://github.com/$REPO/releases/tag/$TAG"
