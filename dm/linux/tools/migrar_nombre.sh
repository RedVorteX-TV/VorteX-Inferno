#!/bin/bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
# =====================================================================================
#  Migración de nombres: D2R Mobile / D2R Vortex → VorteX Inferno (Linux)
#
#  La ejecutan la AppImage (AppRun, antes de abrir el programa) y el instalador (run.sh, antes de entrar en el contenedor).
#  Es idempotente y rápida cuando no queda nada viejo. Solo RENOMBRA dentro de la misma unidad (no copia los ~9 GB) y deja
#  el nombre viejo como enlace simbólico al nuevo, para que los accesos de Steam y las AppImage anteriores sigan funcionando:
#    ~/.config/d2r-mobile/                    → ~/.config/vortex-inferno/              (ubicacion, actualizacion)
#    ~/Games/D2R/                             → ~/Games/VorteX-Inferno/
#    <carpeta>/D2R Vortex|D2R Mobile/          → <carpeta>/VorteX Inferno/               (paquete, partidas, registro)
#    <SD>/D2R/ (datos y, en ext4…, partidas)  → <SD>/VorteX-Inferno/
#    ~/.local/share/d2r-mobile/               → ~/.local/share/vortex-inferno/
#    ~/d2r-build/                             → ~/vortex-inferno-build/
#    vortex-inferno.AppImage (enlace duro a la AppImage instalada) y acceso del menú vortex-inferno.desktop
#  Antes de mover nada copia tus partidas a ~/.config/vortex-inferno/copias/ y, al acabar, comprueba que siguen todas igual.
#  Rutas guardadas que apuntaban a lo viejo (ubicacion, dm/env, enlaces de romfs/, ~/dm-work/data) se reescriben.
#  Registro: ~/.config/vortex-inferno/migracion.log. Para probarlo aparte: HOME=/otra/carpeta bash migrar_nombre.sh
#
#  Name migration D2R Mobile / D2R Vortex → VorteX Inferno. Run by AppRun and by run.sh; idempotent; only renames on the same drive,
#  leaving the old name as a symlink; backs up the saves first and checks them afterwards; rewrites stored paths.
# =====================================================================================
set -u
H=${HOME:?}
NEWCFG=$H/.config/vortex-inferno; OLDCFG=$H/.config/d2r-mobile
OLDTOP=$H/Games/D2R; NEWTOP=$H/Games/VorteX-Inferno
NEWIN="VorteX Inferno"; OLDIN=("D2R Vortex" "D2R Mobile")
LOG=$NEWCFG/migracion.log

# ¿queda algo viejo? (sale en unos milisegundos si no) | anything old left? (fast exit otherwise)
real_dir() { [ -d "$1" ] && [ ! -L "$1" ]; }
pendiente() {
  real_dir "$OLDCFG" && return 0
  real_dir "$OLDTOP" && return 0
  real_dir "$H/d2r-build" && return 0
  real_dir "$H/.local/share/d2r-mobile" && return 0
  [ -f "$H/.local/share/applications/d2r-mobile.desktop" ] && return 0
  local t n; for t in "$NEWTOP" "$OLDTOP"; do for n in "${OLDIN[@]}"; do real_dir "$t/$n" && return 0; done; done
  local d; d=$(sed -n 's/^DESTINO=//p' "$NEWCFG/ubicacion" "$OLDCFG/ubicacion" 2>/dev/null | head -1)
  [ -n "$d" ] && [ "$d" != interna ] && real_dir "$d/D2R" && return 0
  [ ! -e "$NEWTOP/vortex-inferno.AppImage" ] && { [ -f "$NEWTOP/d2r-vortex.AppImage" ] || [ -f "$NEWTOP/D2RMobile.AppImage" ]; } && return 0
  return 1
}
pendiente || exit 0

mkdir -p "$NEWCFG" 2>/dev/null || exit 0
exec 9> "$NEWCFG/.migracion.lock"; flock -n 9 || exit 0   # otra copia ya está migrando | another copy is already migrating
log() { printf '%s %s\n' "$(date '+%F %T')" "$*" >> "$LOG"; [ -n "${MIGRAR_VERBOSE:-}" ] && printf '  %s\n' "$*" >&2; return 0; }
log "=== migración a VorteX Inferno (${0##*/}) ==="

# ---------------------------------------------------------------- 1. configuración
if real_dir "$OLDCFG"; then
  if [ -z "$(ls -A "$NEWCFG" 2>/dev/null | grep -v -e '^migracion.log$' -e '^.migracion.lock$')" ]; then
    # la carpeta nueva solo tiene el registro: se pasa el contenido de la vieja y la vieja queda como enlace
    for f in "$OLDCFG"/* "$OLDCFG"/.[!.]*; do [ -e "$f" ] || [ -L "$f" ] || continue; mv -f "$f" "$NEWCFG/" || log "no pude mover $f"; done
    rmdir "$OLDCFG" 2>/dev/null && ln -s vortex-inferno "$OLDCFG" && log "configuración: $OLDCFG → $NEWCFG"
  else
    # las dos existen: lo que falte en la nueva se trae; lo viejo se queda | both exist: bring over what the new one lacks
    for f in "$OLDCFG"/*; do [ -e "$f" ] && [ ! -e "$NEWCFG/${f##*/}" ] && cp -a "$f" "$NEWCFG/" && log "configuración: copiado ${f##*/}"; done
  fi
fi
CFG=$NEWCFG/ubicacion
cfg_get() { sed -n "s/^$1=//p" "$CFG" 2>/dev/null | head -1; }
DESTINO=$(cfg_get DESTINO); DMH=$(cfg_get DM_HOME)

# ---------------------------------------------------------------- 2. copia de seguridad de las partidas
# Carpetas de juego viejas que existan (con save/) | old game folders present
CAND=()
add_cand() { local c; real_dir "$1" || return; for c in "${CAND[@]}"; do [ "$c" -ef "$1" ] && return; done; CAND+=("$1"); }
[ -n "$DMH" ] && add_cand "$DMH"
for t in "$OLDTOP" "$NEWTOP"; do for n in "${OLDIN[@]}"; do add_cand "$t/$n"; done; done
if [ -n "$DESTINO" ] && [ "$DESTINO" != interna ]; then for n in "${OLDIN[@]}"; do add_cand "$DESTINO/D2R/$n"; done; fi
add_cand "$H/.local/share/d2r-mobile"
# Lo que son partidas y ajustes (no el paquete, ni los datos del juego, ni registros) | saves and settings only
SAVEITEMS=(save save.work stash_backup launcher.cfg sw_custom.txt)
huella() {   # huella <carpeta>: lista ordenada «sha256  ruta» de las partidas | sorted checksum list of the saves
  ( cd "$1" 2>/dev/null || exit 0; for i in "${SAVEITEMS[@]}"; do [ -e "$i" ] && find "$i" -type f -print0; done | sort -z | xargs -0 -r sha256sum )
}
STAMP=$(date +%Y%m%d-%H%M%S); declare -A HUELLA
for c in "${CAND[@]}"; do
  items=(); for i in "${SAVEITEMS[@]}"; do [ -e "$c/$i" ] && items+=("$i"); done
  [ ${#items[@]} -gt 0 ] || continue
  mkdir -p "$NEWCFG/copias"
  b="$NEWCFG/copias/partidas-$(basename "$c" | tr ' ' '-')-$STAMP.tar.gz"
  if tar -C "$c" -czf "$b" "${items[@]}" 2>> "$LOG" && tar -tzf "$b" > /dev/null 2>&1; then
    log "copia de las partidas de $c → $b"
  else
    log "ERROR: no pude hacer la copia de las partidas de $c: no muevo nada"; rm -f "$b"; exit 0
  fi
  HUELLA[$c]=$(huella "$c")
done

# ---------------------------------------------------------------- 3. renombrar (misma unidad: instantáneo)
MAP=()   # pares viejo → nuevo para reescribir rutas guardadas | old → new pairs to rewrite stored paths
renombra() {   # renombra <viejo> <nuevo> <enlace relativo|-> : mueve y deja el viejo como enlace al nuevo
  local a=$1 b=$2 l=$3
  real_dir "$a" || return 0
  if [ -e "$b" ] || [ -L "$b" ]; then log "no renombro $a: ya existe $b (dejo los dos; se usa el nuevo)"; return 0; fi
  mkdir -p "$(dirname "$b")"
  if mv -T "$a" "$b" 2>> "$LOG"; then
    log "renombrado $a → $b"; MAP+=("$a" "$b")
    if [ "$l" != - ]; then ln -s "$l" "$a" 2>/dev/null && log "  enlace $a → $l" || log "  (sin enlace $a: la unidad no admite enlaces)"; fi
  else
    log "ERROR: no pude renombrar $a → $b (se sigue usando el viejo)"
  fi
}
renombra "$OLDTOP" "$NEWTOP" VorteX-Inferno
for n in "${OLDIN[@]}"; do renombra "$NEWTOP/$n" "$NEWTOP/$NEWIN" "$NEWIN"; done
if [ -n "$DESTINO" ] && [ "$DESTINO" != interna ]; then
  renombra "$DESTINO/D2R" "$DESTINO/VorteX-Inferno" VorteX-Inferno
  for n in "${OLDIN[@]}"; do renombra "$DESTINO/VorteX-Inferno/$n" "$DESTINO/VorteX-Inferno/$NEWIN" "$NEWIN"; done
fi
renombra "$H/.local/share/d2r-mobile" "$H/.local/share/vortex-inferno" vortex-inferno
renombra "$H/d2r-build" "$H/vortex-inferno-build" vortex-inferno-build
# Si el renombrado de la carpeta grande no se hizo, la AppImage nueva sigue encontrando la vieja (main_linux.c la busca también).

# ---------------------------------------------------------------- 4. rutas guardadas
# Las rutas pueden estar guardadas con /home/… o con /var/home/… (ArmadaOS): se prueban las dos formas
RH=$(readlink -f "$H" 2>/dev/null || echo "$H")
PAIRS=()
for ((k = 0; k < ${#MAP[@]}; k += 2)); do
  a=${MAP[k]}; b=${MAP[k+1]}; PAIRS+=("$a" "$b")
  case "$a" in "$H"/*) [ "$RH" != "$H" ] && PAIRS+=("$RH${a#"$H"}" "$RH${b#"$H"}");; esac
done
# también las carpetas interiores con el nombre viejo, vistas desde el nombre viejo de la de arriba (rutas sin migrar)
for n in "${OLDIN[@]}"; do
  for base in "$H" "$RH"; do PAIRS+=("$base/Games/D2R/$n" "$base/Games/VorteX-Inferno/$NEWIN" "$base/Games/VorteX-Inferno/$n" "$base/Games/VorteX-Inferno/$NEWIN"); done
  if [ -n "$DESTINO" ] && [ "$DESTINO" != interna ]; then PAIRS+=("$DESTINO/D2R/$n" "$DESTINO/VorteX-Inferno/$NEWIN" "$DESTINO/VorteX-Inferno/$n" "$DESTINO/VorteX-Inferno/$NEWIN"); fi
done
for base in "$H" "$RH"; do PAIRS+=("$base/Games/D2R" "$base/Games/VorteX-Inferno"); done
[ -n "$DESTINO" ] && [ "$DESTINO" != interna ] && PAIRS+=("$DESTINO/D2R" "$DESTINO/VorteX-Inferno")
nueva_ruta() {   # nueva_ruta <ruta> → la ruta con el prefijo viejo más largo cambiado, solo si el destino existe | longest old prefix rewritten
  local p=$1 k a b r best=$1 bl=0
  for ((k = 0; k < ${#PAIRS[@]}; k += 2)); do
    a=${PAIRS[k]}; b=${PAIRS[k+1]}
    case "$p" in "$a"|"$a"/*) r="$b${p#"$a"}"; [ ${#a} -gt $bl ] && { [ -e "$r" ] || [ -L "$r" ]; } && { best=$r; bl=${#a}; };; esac
  done
  printf '%s' "$best"
}
reescribe_kv() {   # reescribe_kv <archivo> <CLAVE>… : cambia las rutas de esas líneas CLAVE=ruta
  local f=$1; shift; [ -f "$f" ] || return 0
  local tmp=$f.migr.$$ line k v nv cambio=0
  while IFS= read -r line || [ -n "$line" ]; do
    for k in "$@"; do
      case "$line" in "$k="*) v=${line#"$k="}; nv=$(nueva_ruta "$v"); [ "$nv" != "$v" ] && { line="$k=$nv"; cambio=1; log "  $f: $k=$nv"; };; esac
    done
    printf '%s\n' "$line"
  done < "$f" > "$tmp"
  if [ $cambio = 1 ]; then mv -f "$tmp" "$f"; else rm -f "$tmp"; fi
}
reescribe_kv "$CFG" DM_HOME DATOS
# carpeta de juego actual (la que diga ubicacion o la estándar) | current game folder
GH=$(cfg_get DM_HOME); [ -n "$GH" ] && [ -d "$GH" ] || GH=$NEWTOP/$NEWIN
for g in "$GH" "$NEWTOP/$NEWIN"; do
  [ -d "$g" ] || continue
  reescribe_kv "$g/dm/env" DM_GAME_DATA
  # enlaces absolutos dentro (romfs/data/*.data → datos del juego) | absolute symlinks inside
  while IFS= read -r -d '' l; do
    t=$(readlink "$l"); case "$t" in /*) ;; *) continue;; esac
    nt=$(nueva_ruta "$t"); [ "$nt" != "$t" ] && ln -sfn "$nt" "$l" && log "  enlace $l → $nt"
  done < <(find "$g/" -maxdepth 4 -path "$g/save" -prune -o -type l -print0 2>/dev/null)
done
# ~/dm-work/data (con destino externo es un enlace a <SD>/…/datos) | with an external destination it is a symlink to the SD
if [ -L "$H/dm-work/data" ]; then
  t=$(readlink "$H/dm-work/data"); nt=$(nueva_ruta "$t"); [ "$nt" != "$t" ] && ln -sfn "$nt" "$H/dm-work/data" && log "  enlace ~/dm-work/data → $nt"
fi

# ---------------------------------------------------------------- 5. AppImage y acceso del menú
if [ -d "$NEWTOP" ] && [ ! -e "$NEWTOP/vortex-inferno.AppImage" ]; then
  for o in d2r-vortex.AppImage D2RMobile.AppImage; do
    [ -f "$NEWTOP/$o" ] || continue
    { ln -f "$NEWTOP/$o" "$NEWTOP/vortex-inferno.AppImage" 2>/dev/null || cp -f "$NEWTOP/$o" "$NEWTOP/vortex-inferno.AppImage"; } \
      && log "vortex-inferno.AppImage = $o (los nombres viejos siguen valiendo)"; break
  done
fi
AP=$H/.local/share/applications
if [ -f "$AP/d2r-mobile.desktop" ]; then
  if [ ! -f "$AP/vortex-inferno.desktop" ] && [ -e "$NEWTOP/vortex-inferno.AppImage" ]; then
    printf '[Desktop Entry]\nType=Application\nName=VorteX Inferno\nExec="%s"\nPath=%s\nIcon=applications-games\nCategories=Game;\nTerminal=false\n' \
      "$NEWTOP/vortex-inferno.AppImage" "$NEWTOP" > "$AP/vortex-inferno.desktop" && log "acceso del menú: vortex-inferno.desktop"
  fi
  [ -f "$AP/vortex-inferno.desktop" ] && rm -f "$AP/d2r-mobile.desktop" && log "quitado d2r-mobile.desktop"
  command -v update-desktop-database > /dev/null && update-desktop-database "$AP" 2>/dev/null
fi

# ---------------------------------------------------------------- 6. comprobar las partidas
for c in "${!HUELLA[@]}"; do
  n=$(nueva_ruta "$c"); [ -d "$n" ] || n=$c
  if [ "$(huella "$n")" = "${HUELLA[$c]}" ]; then log "partidas comprobadas en $n: $(printf '%s\n' "${HUELLA[$c]}" | grep -c .) archivos, todos iguales"
  else log "AVISO: las partidas de $n no coinciden con las de antes; la copia está en $NEWCFG/copias"; fi
done
log "=== fin ==="
exit 0
