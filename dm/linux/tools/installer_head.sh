#!/bin/bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
# =====================================================================================
#  VorteX Inferno para Linux ARM64 (ArmadaOS / AYN Odin 3) — instalador todo en uno
#
#  Uso:   bash run.sh                                   (busca tus .nsp y prod.keys y te pregunta)
#         bash run.sh base.nsp update.nsp dlc.nsp prod.keys   (o dándoselos directamente, en cualquier orden)
#         bash run.sh --destino                         (volver a elegir dónde se instala: memoria interna o tarjeta SD)
#         bash run.sh --destino=/run/media/…/SD         (o decírselo directamente; --destino=interna para la memoria interna)
#
#  Si junto a este run.sh (o en Descargas) está la AppImage publicada de esta misma versión
#  (vortex-inferno-…-aarch64.AppImage), se usa esa y no se compila nada en el paso 5.
#  VORTEX_APPIMAGE=/ruta/a/la.AppImage para indicarla tú; VORTEX_BUILD=1 para compilar siempre.
#  (Los nombres D2R_APPIMAGE, D2R_BUILD, D2R_UI, D2R_DESTINO, D2R_NO_BOX y D2R_OLDNSP de versiones anteriores siguen valiendo.)
#
#  Hace, en orden (si se corta, vuelve a ejecutarlo y sigue donde iba):
#    0. Pasa a los nombres de VorteX Inferno lo instalado con versiones anteriores (~/Games/D2R, ~/.config/d2r-mobile,
#       el contenedor "d2r", ~/d2r-build…): migrar_nombre.sh, con copia de tus partidas antes
#    1. Crea un contenedor toolbox/distrobox "vortex-inferno" (Fedora) e instala lo necesario (incluye hactool)
#    2. Saca el código del port (va dentro de este archivo)
#    E. Comprueba TU DLC Reign of the Warlock y extrae de TUS .nsp (juego base + actualización 1.0.35.0)
#       con TUS prod.keys: ExeFS + RomFS
#    3. Genera el paquete de importación a partir de esos archivos
#    4. Comprueba la reescritura del juego (tiene que salir todo OK)
#    5. Construye la AppImage
#    6. Deja todo listo en el destino:  vortex-inferno-…AppImage + "VorteX Inferno/"
#
#  No descarga ni comparte nada del juego: solo lee tus .nsp y tus claves, en esta consola.
#  Espacio: ~20 GB libres donde lo instales (se quedan ~9 GB: los datos del juego extraídos). En la SD van los datos del juego
#  y, si la tarjeta es ext4/btrfs/f2fs/xfs, también tus partidas y el paquete; la AppImage siempre queda en ~/Games/VorteX-Inferno.
#  Registro completo: ~/vortex-inferno-run.log
# =====================================================================================
[ -n "${BASH_VERSION:-}" ] || exec bash "$0" "$@"   # por si lo lanzan con sh
set -uo pipefail
# variables de versiones anteriores (D2R_*): las lanzan los launchers de la 1.1.0 y anteriores al actualizar | old variable names
for v in UI APPIMAGE BUILD DESTINO NO_BOX OLDNSP; do o=D2R_$v; n=VORTEX_$v; [ -z "${!n:-}" ] && [ -n "${!o:-}" ] && export "$n=${!o}"; done
LOG=$HOME/vortex-inferno-run.log
BOX=vortex-inferno
FEDORA=43
W=$HOME/vortex-inferno-build          # código, salida y AppImage (fuera de la SD: necesita permisos de Linux)
export DM_ROOT=$HOME/dm-work          # cachés del generador (~1 GB)

c_ok=$'\e[32m'; c_err=$'\e[31m'; c_inf=$'\e[36m'; c_off=$'\e[0m'
say()  { echo "${c_inf}==>${c_off} $*" | tee -a "$LOG"; }
ok()   { echo "${c_ok}  ✔${c_off} $*" | tee -a "$LOG"; }
die()  { echo "${c_err}  ✘ ERROR:${c_off} $*" | tee -a "$LOG"; echo "  (registro completo: $LOG)"; exit 1; }

# ---------------------------------------------------------------- 0. dónde instalar
in_box() { [ -f /run/.toolboxenv ] || [ -f /run/.containerenv ] || [ -n "${CONTAINER_ID:-}" ]; }
CFG=$HOME/.config/vortex-inferno/ubicacion   # DESTINO=interna|<punto de montaje>, DM_HOME=…, DATOS=… (lo lee la app)
# 0. nombres viejos → VorteX Inferno (fuera del contenedor: también renombra el contenedor). migrar_nombre.sh va en el código de este archivo.
# Old names → VorteX Inferno (outside the container, which it may rename too). migrar_nombre.sh comes from this file's payload.
if ! in_box; then
  MIG=$HOME/.cache/vortex-migrar_nombre.sh; mkdir -p "$HOME/.cache"
  L0=$(grep -an '^__PAYLOAD_BELOW__$' "$0" | cut -d: -f1)
  if [ -n "$L0" ] && tail -n +$((L0 + 1)) "$0" | tar xzO --wildcards '*/dm/linux/tools/migrar_nombre.sh' > "$MIG" 2>/dev/null && [ -s "$MIG" ]; then
    MIGRAR_VERBOSE=1 bash "$MIG" 2>&1 | tee -a "$LOG"
  fi
  rm -f "$MIG"
  # contenedor "d2r" de versiones anteriores → "vortex-inferno" (podman rename; si no se puede, se sigue usando "d2r")
  # old "d2r" container → "vortex-inferno" (podman rename; if that fails the old one keeps being used)
  if command -v distrobox >/dev/null && ! distrobox list 2>/dev/null | grep -qw "$BOX" && distrobox list 2>/dev/null | grep -qw d2r; then
    if command -v podman >/dev/null && { podman stop -t 5 d2r >/dev/null 2>&1; podman rename d2r "$BOX" >> "$LOG" 2>&1; }; then
      echo "  contenedor d2r → $BOX" | tee -a "$LOG"
      # su acceso «terminal del contenedor» se quita y no se crea otro: vortex-inferno.desktop es el del juego (paso 6)
      # its "container terminal" menu entry is removed and not recreated: vortex-inferno.desktop is the game's (step 6)
      rm -f "$HOME/.local/share/applications/d2r.desktop"
    else BOX=d2r; fi
  elif command -v toolbox >/dev/null && ! command -v distrobox >/dev/null && ! toolbox list -c 2>/dev/null | grep -qw "$BOX" && toolbox list -c 2>/dev/null | grep -qw d2r; then
    { command -v podman >/dev/null && podman stop -t 5 d2r >/dev/null 2>&1; podman rename d2r "$BOX" >> "$LOG" 2>&1; } || BOX=d2r
  fi
fi
cfg_get() { sed -n "s/^$1=//p" "$CFG" 2>/dev/null | head -1; }
gb_free() { df -Pk "$1" 2>/dev/null | awk 'NR==2{print int($4/1048576)}'; }
linuxfs() { case "$(stat -f -c %T "$1" 2>/dev/null)" in ext2/ext3|ext4|btrfs|xfs|f2fs) return 0;; esac; return 1; }
# Unidades donde se puede instalar: tarjetas SD y discos montados en /run/media, /media, /mnt (con permiso de escritura)
list_mounts() {
  findmnt -rn -o TARGET,FSTYPE 2>/dev/null | while read -r t f; do
    t=$(printf '%b' "$t")
    case "$t" in /run/media/*|/media/*|/mnt/*|/var/mnt/*) ;; *) continue;; esac
    case "$f" in ext2|ext3|ext4|btrfs|xfs|f2fs|exfat|vfat|ntfs|ntfs3|fuseblk) ;; *) continue;; esac
    [ -w "$t" ] && printf '%s\t%s\n' "$t" "$f"
  done
}
choose_dest() {   # en el sistema (fuera del contenedor), con terminal
  local -a T F; local i n t f
  while IFS=$'\t' read -r t f; do T+=("$t"); F+=("$f"); done < <(list_mounts)
  echo "  ¿Dónde instalo el juego? (necesita ~20 GB)" >&2
  printf "   1) Memoria interna — %s GB libres\n" "$(gb_free "$HOME")" >&2
  for i in "${!T[@]}"; do
    n=""; case "${F[$i]}" in ext*|btrfs|xfs|f2fs) ;; *) n=" (${F[$i]}: aquí solo van los datos del juego; partidas y paquete, en la interna)";; esac
    printf "   %d) %s — %s GB libres%s\n" $((i+2)) "${T[$i]}" "$(gb_free "${T[$i]}")" "$n" >&2
  done
  read -r -p "  Número [1]: " n
  if [[ "$n" =~ ^[0-9]+$ ]] && [ "$n" -ge 2 ] && [ "$n" -le $(( ${#T[@]} + 1 )) ]; then echo "${T[$((n-2))]}"; else echo interna; fi
}
DESTINO=; ASKDEST=0; REST=()
for a in "$@"; do case "$a" in --destino) ASKDEST=1;; --destino=*) DESTINO=${a#--destino=};; *) REST+=("$a");; esac; done
set -- "${REST[@]}"
if ! in_box; then
  [ -z "$DESTINO" ] && [ $ASKDEST = 0 ] && DESTINO=${VORTEX_DESTINO:-}
  [ -z "$DESTINO" ] && [ $ASKDEST = 0 ] && DESTINO=$(cfg_get DESTINO)
  if [ -z "$DESTINO" ]; then
    if [ -z "${VORTEX_UI:-}" ] && [ -t 0 ]; then DESTINO=$(choose_dest); else DESTINO=interna; fi
  fi
  [ "$DESTINO" = interna ] || DESTINO=$(readlink -f "$DESTINO")
  [ "$DESTINO" = interna ] || [ -d "$DESTINO" ] || { echo "No existe el destino $DESTINO" >&2; exit 1; }
  set -- "--destino=$DESTINO" "$@"
  # el contenedor no siempre hereda las variables: se pasan como opciones | the container may not inherit variables
  [ -n "${VORTEX_UI:-}" ] && set -- --ui "$@"
  [ -n "${VORTEX_OLDNSP:-}" ] && set -- "--oldnsp=$(readlink -f "$VORTEX_OLDNSP")" "$@"
fi

# ---------------------------------------------------------------- 1. contenedor
if ! in_box && [ -z "${VORTEX_NO_BOX:-}" ]; then
  echo "=== $(date) ===" >> "$LOG"
  # copia de este script en $HOME: dentro del contenedor la SD puede no verse igual
  SELF=$HOME/.cache/vortex-inferno-run.sh; mkdir -p "$HOME/.cache"; cp -f "$0" "$SELF" || die "no puedo copiar el script a $SELF"
  # rutas que el usuario pasó: absolutas, para que valgan dentro del contenedor
  ARGS=(); for a in "$@"; do case "$a" in --*) ARGS+=("$a");; *) ARGS+=("$(readlink -f "$a" 2>/dev/null || echo "$a")");; esac; done
  # AppImage ya hecha (la de la página de versiones): junto al script, en la carpeta actual o en Descargas
  if [ -z "${VORTEX_BUILD:-}" ]; then
    PRE=${VORTEX_APPIMAGE:-}
    if [ -z "$PRE" ]; then
      for d in "$(dirname "$(readlink -f "$0")")" "$PWD" "$HOME/Descargas" "$HOME/Downloads"; do
        f=$(ls -t "$d"/vortex-inferno-*-aarch64.AppImage "$d"/d2r-vortex-*-aarch64.AppImage "$d"/D2RMobile-*-aarch64.AppImage 2>/dev/null | head -1); [ -n "$f" ] && { PRE=$f; break; }
      done
    fi
    [ -n "$PRE" ] && ARGS=("--appimage=$(readlink -f "$PRE")" "${ARGS[@]}")
  fi
  if command -v distrobox >/dev/null; then
    if ! distrobox list 2>/dev/null | grep -qw "$BOX"; then
      say "Creando el contenedor distrobox '$BOX' (Fedora $FEDORA, solo la primera vez, unos minutos)"
      distrobox create -Y --no-entry -n "$BOX" -i "registry.fedoraproject.org/fedora-toolbox:$FEDORA" >> "$LOG" 2>&1 || die "no se pudo crear el contenedor"
    fi
    exec distrobox enter "$BOX" -- bash "$SELF" "${ARGS[@]}"
  elif command -v toolbox >/dev/null; then
    if ! toolbox list -c 2>/dev/null | grep -qw "$BOX"; then
      say "Creando el contenedor toolbox '$BOX' (Fedora $FEDORA, solo la primera vez, unos minutos)"
      toolbox create -y -c "$BOX" --distro fedora --release "$FEDORA" >> "$LOG" 2>&1 || die "no se pudo crear el contenedor"
    fi
    exec toolbox run -c "$BOX" bash "$SELF" "${ARGS[@]}"
  else
    say "No hay toolbox ni distrobox: sigo en el sistema directamente (VORTEX_NO_BOX)"
  fi
fi

[ "$(uname -m)" = aarch64 ] || die "esto es para ARM64 y esta máquina es $(uname -m)"
PREBUILT=; REST=()
for a in "$@"; do case "$a" in --appimage=*) PREBUILT=${a#--appimage=};; --destino=*) DESTINO=${a#--destino=};; --ui) export VORTEX_UI=1;; --oldnsp=*) export VORTEX_OLDNSP=${a#--oldnsp=};; *) REST+=("$a");; esac; done
set -- "${REST[@]}"; DESTINO=${DESTINO:-interna}
[ -z "$PREBUILT" ] && [ -z "${VORTEX_BUILD:-}" ] && [ -n "${VORTEX_APPIMAGE:-}" ] && PREBUILT=$(readlink -f "$VORTEX_APPIMAGE")
if [ -n "$PREBUILT" ] && [ ! -f "$PREBUILT" ]; then
  say "no veo $PREBUILT desde el contenedor (¿está en la SD?): muévela a tu carpeta personal. Sigo y la compilo yo"; PREBUILT=
fi

say "Paso 1/6 — instalando herramientas (solo la primera vez tarda)"
# marcas de «ya hecho» (las de versiones anteriores, con «d2r», también valen) | "already done" markers (the older d2r ones count too)
[ -f "$HOME/.cache/d2r-deps-ok-3" ] && mv -f "$HOME/.cache/d2r-deps-ok-3" "$HOME/.cache/vortex-deps-ok-3"
[ -f "$HOME/.local/bin/.hactool-d2r-2" ] && mv -f "$HOME/.local/bin/.hactool-d2r-2" "$HOME/.local/bin/.hactool-vortex-2"
[ -f "$HOME/.local/bin/.nstool-d2r-1" ] && mv -f "$HOME/.local/bin/.nstool-d2r-1" "$HOME/.local/bin/.nstool-vortex-1"
if [ ! -f "$HOME/.cache/vortex-deps-ok-3" ]; then
  if command -v dnf >/dev/null; then
    SUDO=sudo; [ -n "${VORTEX_UI:-}" ] && SUDO="sudo -n"   # sin terminal (launcher) sudo no puede pedir contraseña | no terminal: sudo cannot prompt
    $SUDO dnf install -y --skip-unavailable git clang lld llvm cmake make pkgconf-pkg-config \
      python3-pip python3-pillow python3-numpy python3-cryptography SDL2-devel vulkan-loader-devel vulkan-headers \
      spirv-tools glslc squashfs-tools curl file tar findutils which xz dotnet-sdk-10.0 \
      gcc make perl-Digest-SHA >> "$LOG" 2>&1 \
      || die "dnf no pudo instalar los paquetes${VORTEX_UI:+ (si tu contenedor pide contraseña para sudo, ejecuta una vez «bash run.sh» en una terminal)}"
  else
    die "este entorno no tiene dnf; ejecútalo en ArmadaOS (crea el contenedor Fedora él solo)"
  fi
  # .NET 10: si la distro no lo trae, el instalador oficial de Microsoft en ~/.dotnet
  if ! { command -v dotnet >/dev/null && dotnet --list-sdks 2>/dev/null | grep -q '^10\.'; }; then
    say "Instalando .NET 10 SDK en ~/.dotnet"
    curl -fsSL https://dot.net/v1/dotnet-install.sh -o /tmp/dotnet-install.sh >> "$LOG" 2>&1 || die "no pude descargar dotnet-install.sh"
    bash /tmp/dotnet-install.sh --channel 10.0 --install-dir "$HOME/.dotnet" >> "$LOG" 2>&1 || die "falló la instalación de .NET 10"
  fi
  python3 -m pip install --user pillow numpy lz4 capstone unicorn cryptography >> "$LOG" 2>&1 \
    || python3 -m pip install --user --break-system-packages pillow numpy lz4 capstone unicorn cryptography >> "$LOG" 2>&1 \
    || die "pip no pudo instalar los módulos de Python"
fi
export PATH="$HOME/.dotnet:$HOME/.local/bin:$PATH"
# hactool (abre los .nsp con tus claves), compilado del código oficial (commit 1d64a83, el que usa el proyecto) con dos
# arreglos para ARM64: búsqueda binaria de la tabla BKTR sin desbordamiento (mid == 0) y char con signo / sin
# optimizaciones agresivas como en x86. La versión sin arreglar se cuelga (segfault) al extraer la actualización.
if [ ! -f "$HOME/.local/bin/.hactool-vortex-2" ]; then
  say "Compilando hactool (versión arreglada para ARM64)"
  rm -rf /tmp/hactool && git clone -q https://github.com/SciresM/hactool /tmp/hactool >> "$LOG" 2>&1 || die "no pude descargar hactool"
  ( cd /tmp/hactool && git checkout -q 1d64a83 && cp config.mk.template config.mk \
    && sed -i 's/high = mid - 1;/if (mid == 0) break; high = mid - 1;/' bktr.c \
    && sed -i 's/^CFLAGS = .*/CFLAGS = -O1 -g -Wall -std=gnu11 -fPIC -fsigned-char -fno-strict-aliasing -fwrapv/' config.mk \
    && make -j"$(nproc)" ) >> "$LOG" 2>&1 || die "no compiló hactool"
  mkdir -p "$HOME/.local/bin" && cp /tmp/hactool/hactool "$HOME/.local/bin/hactool" && touch "$HOME/.local/bin/.hactool-vortex-2" && rm -rf /tmp/hactool
fi
# nstool (https://github.com/jakcron/nstool): extrae la actualización (RomFS de parche) donde hactool se cuelga
if [ ! -x "$HOME/.local/bin/nstool" ] || [ ! -f "$HOME/.local/bin/.nstool-vortex-1" ]; then
  say "Compilando nstool (unos minutos)"
  rm -rf /tmp/nstool && git clone -q https://github.com/jakcron/nstool /tmp/nstool >> "$LOG" 2>&1 || die "no pude descargar nstool"
  ( cd /tmp/nstool && git checkout -q cfb826c && git submodule update --init -q \
    && sed -i 's/^CXXFLAGS = -std=c++11 /CXXFLAGS = -std=c++11 -include cstdint /' makefile deps/*/makefile \
    && make deps -j"$(nproc)" CC=clang CXX=clang++ && make -j"$(nproc)" CC=clang CXX=clang++ ) >> "$LOG" 2>&1 || die "no compiló nstool"
  cp /tmp/nstool/bin/nstool "$HOME/.local/bin/nstool" && touch "$HOME/.local/bin/.nstool-vortex-1" && rm -rf /tmp/nstool
fi
export NSTOOL=$HOME/.local/bin/nstool
miss=()
for c in clang cmake pkg-config dotnet spirv-opt spirv-val glslc llvm-objdump mksquashfs curl file hactool shasum; do command -v $c >/dev/null || miss+=("$c"); done
pkg-config --exists sdl2 || miss+=("SDL2-devel"); pkg-config --exists vulkan || miss+=("vulkan-loader-devel")
python3 -c "import PIL,numpy,lz4,capstone,unicorn" 2>/dev/null || miss+=("módulos Python")
dotnet --list-sdks 2>/dev/null | grep -q '^10\.' || miss+=(".NET 10 SDK")
[ ${#miss[@]} -eq 0 ] || die "faltan: ${miss[*]}"
touch "$HOME/.cache/vortex-deps-ok-3"; ok "herramientas listas"

# ---------------------------------------------------------------- 2. código
say "Paso 2/6 — preparando el código del port"
SRC=$W/src; mkdir -p "$W"
# si ahí hay un repositorio git (quien desarrolla el port), no se toca: el código del instalador va a otra carpeta
# a git checkout there (the port's developer) is never overwritten: the installer's code goes elsewhere
[ -d "$SRC/.git" ] && SRC=$W/src-instalador
STAMP=$(sed -n '/^__PAYLOAD_ID__=/{s/.*=//;p;q}' "$0")
if [ ! -f "$SRC/.payload-$STAMP" ]; then
  rm -rf "$SRC"; mkdir -p "$SRC"
  LINE=$(grep -an '^__PAYLOAD_BELOW__$' "$0" | cut -d: -f1)
  tail -n +$((LINE + 1)) "$0" | tar xz -C "$SRC" --strip-components=1 || die "no pude extraer el código"
  touch "$SRC/.payload-$STAMP"
fi
P=$(head -1 "$SRC/dm/PRODUCT" | tr -d '[:space:]'); ok "código $P en $SRC"

# ---------------------------------------------------------------- D. dónde va cada cosa
# Datos del juego extraídos (lo grande, ~9 GB): $DM_ROOT/data, que con destino externo es un enlace a <destino>/VorteX-Inferno/datos.
# Carpeta del juego (paquete + partidas + registro): ~/Games/VorteX-Inferno/VorteX Inferno, o <destino>/VorteX-Inferno/VorteX Inferno si la
# unidad es ext4/btrfs/xfs/f2fs (en exFAT/FAT/NTFS no se pueden crear los enlaces que usa la app). Datos con destino externo: <destino>/VorteX-Inferno/datos.
# La AppImage siempre en ~/Games/VorteX-Inferno (18 MB): Steam no cambia nunca.
# Si cambias de destino, lo que ya había se mueve (también tus partidas).
mkdir -p "$DM_ROOT"
mover() {   # mover <origen> <destino>: copia, comprueba y borra el origen (vale entre unidades distintas)
  local a=$1 b=$2 need have
  need=$(du -sk "$a" 2>/dev/null | cut -f1); have=$(df -Pk "$(dirname "$b")" | awk 'NR==2{print $4}')
  [ "${need:-0}" -lt "${have:-0}" ] || die "no cabe: hacen falta $((need/1048576 + 1)) GB en $(dirname "$b")"
  say "moviendo $a → $b ($((need/1048576)) GB; tarda un rato)"
  local sum='{ s += $1; n++ } END { print n + 0, s + 0 }'
  mkdir -p "$b" && cp -r --no-preserve=ownership "$a/." "$b/" \
    && [ "$(find "$b" -type f -printf '%s\n' | awk "$sum")" = "$(find "$a" -type f -printf '%s\n' | awk "$sum")" ] \
    && rm -rf "$a" || die "no pude mover $a a $b (el original sigue en su sitio)"
}
if [ "$DESTINO" = interna ]; then
  DATOS=$DM_ROOT/data; GH=$HOME/Games/VorteX-Inferno/"VorteX Inferno"
  if [ -L "$DM_ROOT/data" ]; then old=$(readlink -f "$DM_ROOT/data"); rm -f "$DM_ROOT/data"; [ -d "$old" ] && [ -n "$(ls -A "$old")" ] && mover "$old" "$DATOS"; fi
  unset DM_EXTRACT_TMP
else
  [ -d "$DESTINO" ] && [ -w "$DESTINO" ] || die "no puedo escribir en $DESTINO (¿está la tarjeta metida y montada?)"
  DATOS=$DESTINO/VorteX-Inferno/datos; mkdir -p "$DATOS" || die "no puedo crear $DATOS"
  if linuxfs "$DESTINO"; then GH=$DESTINO/VorteX-Inferno/"VorteX Inferno"; else GH=$HOME/Games/VorteX-Inferno/"VorteX Inferno"; fi
  if ! [ "$DM_ROOT/data" -ef "$DATOS" ]; then
    if [ -L "$DM_ROOT/data" ]; then old=$(readlink -f "$DM_ROOT/data"); rm -f "$DM_ROOT/data"; [ -d "$old" ] && [ -n "$(ls -A "$old")" ] && mover "$old" "$DATOS"
    elif [ -d "$DM_ROOT/data" ]; then [ -n "$(ls -A "$DM_ROOT/data")" ] && mover "$DM_ROOT/data" "$DATOS"; rm -rf "$DM_ROOT/data"; fi
    ln -sfn "$DATOS" "$DM_ROOT/data" || die "no puedo enlazar $DM_ROOT/data → $DATOS"
  fi
  export DM_EXTRACT_TMP=$DESTINO/VorteX-Inferno/.temporal   # lo que hactool / nstool sacan de paso, también fuera de la memoria interna
fi
OLDGH=$(cfg_get DM_HOME)   # (los nombres viejos ya los ha pasado migrar_nombre.sh al nuevo) | old names were already migrated
[ -z "$OLDGH" ] && for o in "VorteX Inferno" "D2R Vortex" "D2R Mobile"; do [ -d "$HOME/Games/VorteX-Inferno/$o" ] && [ ! -L "$HOME/Games/VorteX-Inferno/$o" ] && { OLDGH=$HOME/Games/VorteX-Inferno/$o; break; }; done
if [ -n "$OLDGH" ] && [ -d "$OLDGH" ] && [ "$OLDGH" != "$GH" ] && ! [ -e "$GH" ]; then mkdir -p "$(dirname "$GH")"; mover "$OLDGH" "$GH"; fi
ok "destino: $([ "$DESTINO" = interna ] && echo "memoria interna" || echo "$DESTINO") — datos en $(readlink -f "$DATOS" 2>/dev/null || echo "$DATOS"), partidas en $GH"

# ---------------------------------------------------------------- E. extraer de tus .nsp y comprobar el DLC
# Hacen falta tres .nsp tuyos: el juego base, la actualización 1.0.35.0 y el DLC Reign of the Warlock. Se reconocen por lo
# que llevan dentro (nsp_ident.py lee las cabeceras con tu header_key), así que da igual el orden o cómo se llamen.
# El DLC es solo el pase de la expansión (~100 KB; su contenido ya viene en el juego base): se comprueba que sea el de
# Diablo II: Resurrected (título 0100726014353001) y se apunta en $DLCOK. Si el juego ya estaba extraído de antes y aún
# no se había comprobado el DLC, solo se pide el DLC.
UPD=$DM_ROOT/data/switch/3.4.95035/Update
OLDUPD=$DM_ROOT/data/switch/3.3.94012/Update   # extracción de la 1.0.34.0 (versión anterior del port)
DLCOK=$DM_ROOT/data/switch/3.4.95035/dlc-warlock.ok
NEED_X=1; [ -f "$UPD/ExeFS/main" ] && [ -f "$UPD/RomFS/data/build_manifest.psv" ] && NEED_X=0
NEED_D=1; [ -f "$DLCOK" ] && NEED_D=0
# Instalaciones de antes de esta comprobación: el juego ya está extraído de TUS .nsp (no se puede extraer sin ellos), así que
# no se vuelve a pedir el DLC (al rehacer el paquete desde el launcher no hay terminal y fallaba). Se apunta como «previa».
# Installs older than this check: the game was already extracted from YOUR .nsp, so the DLC is not asked again.
if [ $NEED_X = 0 ] && [ $NEED_D = 1 ]; then
  mkdir -p "$(dirname "$DLCOK")" && printf 'TITULO=0100726014353001\nPREVIA=1 (juego ya extraído antes de la comprobación)\nFECHA=%s\n' "$(date -Iseconds)" > "$DLCOK" && NEED_D=0
fi
if [ $NEED_X = 0 ] && [ $NEED_D = 0 ]; then
  say "Paso E — los archivos del juego ya estaban extraídos ($UPD) y el DLC Reign of the Warlock comprobado"
else
  [ $NEED_X = 0 ] && say "Paso E — los archivos del juego ya estaban extraídos; falta comprobar tu DLC Reign of the Warlock"
  free=$(gb_free "$(readlink -f "$DATOS")")
  [ $NEED_X = 0 ] || [ "$DESTINO" = interna ] || [ "$(gb_free "$HOME")" -ge 3 ] || die "en la memoria interna hacen falta al menos 3 GB libres (herramientas y paquete)"
  pick() {   # pick <patrón> <qué>  → elige un archivo de los encontrados
    local pat=$1 what=$2 i n; local -a L
    mapfile -t L < <(for b in "$PWD" "$(dirname "$(readlink -f "$0")")" "$HOME" /run/media /media /mnt /var/mnt; do [ -d "$b" ] && find "$b" -maxdepth 6 -type f -iname "$pat" 2>/dev/null; done | grep -v "$W" | sort -u)
    if [ ${#L[@]} -eq 0 ]; then read -r -p "  No encuentro $what. Escribe su ruta: " n; echo "$n"; return; fi
    echo "  $what:" >&2
    for i in "${!L[@]}"; do printf "   %d) %s  (%s)\n" $((i+1)) "${L[$i]}" "$(du -h --apparent-size "${L[$i]}" | cut -f1)" >&2; done
    read -r -p "  Número: " n; echo "${L[$((n-1))]:-}"
  }
  # Si ya tienes extraída la 1.0.34 (versión anterior del port), basta con la actualización 1.0.35: lo que la
  # 1.0.35 necesita del juego base ya está en esa extracción. Los archivos que no cambian se enlazan (no ocupan más).
  # Dónde está cada dato del juego base dentro de tu extracción lo dice una tabla que va con el port (solo nombres de
  # archivo y posiciones); si está a mano el .nsp de la 1.0.34 se usa ese en su lugar.
  MODO=completo; OLDNSP=
  if [ $NEED_X = 1 ] && [ -f "$OLDUPD/ExeFS/main" ] && [ -f "$OLDUPD/RomFS/data/build_manifest.psv" ]; then
    OLDNSP=${VORTEX_OLDNSP:-}
    [ -n "$OLDNSP" ] || OLDNSP=$(for b in "$PWD" "$(dirname "$(readlink -f "$0")")" "$HOME" /run/media /media /mnt /var/mnt; do [ -d "$b" ] && find "$b" -maxdepth 6 -type f -iname '*.nsp' 2>/dev/null; done | grep -v "$W" | grep -i -E 'v2228224|1\.0\.34' | head -1)
    [ -n "$OLDNSP" ] && [ -f "$OLDNSP" ] || OLDNSP=
    MODO=actualizar
  fi
  # Argumentos: los paquetes (.nsp / .xci) en cualquier orden y el prod.keys
  KEYS=; PK=()
  for a in "$@"; do case "$a" in -) ;; *.nsp|*.NSP|*.xci|*.XCI) PK+=("$a");; *) KEYS=$a;; esac; done   # «-» = sin juego base (launcher)
  if [ -z "$KEYS" ]; then
    [ -z "${VORTEX_UI:-}" ] || die "falta el prod.keys"
    KEYS=$(pick 'prod.keys' "tu prod.keys")
  fi
  [ -f "$KEYS" ] || die "no existe: $KEYS"
  mkdir -p "$DM_ROOT"
  # Copia privada de tus claves (en /tmp, solo legible por ti, se borra al acabar); si hactool aún se queja de
  # alguna línea, se quita esa también y se reintenta. Tu prod.keys original no se toca.
  KC=$(umask 077; mktemp /tmp/vortex-keys.XXXXXX) || die "no puedo crear la copia de las claves"
  trap 'rm -f "$KC" "$KC.out"' EXIT
  # Solo las claves que hacen falta para abrir .nsp (cabecera, área de claves de aplicación, titlekek y master keys
  # con sus fuentes); sin finales de línea de Windows (\r), que hacen que hactool vea longitudes incorrectas.
  tr -d '\r' < "$KEYS" | grep -i -E '^[[:space:]]*(header_key|header_kek_source|header_key_source|aes_kek_generation_source|aes_key_generation_source|key_area_key_application_(source|[0-9a-f]{2})|titlekek_(source|[0-9a-f]{2})|master_key_[0-9a-f]{2})[[:space:]]*=' > "$KC"
  [ -s "$KC" ] || die "tu prod.keys no tiene las claves necesarias (header_key, master_key_XX…)"
  # Qué es cada paquete, por dentro | what each package is, from its contents
  NSP_B=; NSP_U=; NSP_D=
  clasifica() {   # clasifica <paquete>…  → NSP_B / NSP_U / NSP_D
    local role ids p
    while IFS=$'\t' read -r role ids p; do
      [ -n "$p" ] || die "${role:-no se pudieron leer los paquetes}"
      case "$role" in
        base|xci) NSP_B=$p; ok "juego base: $(basename "$p")";;
        update)   NSP_U=$p; ok "actualización: $(basename "$p")";;
        warlock)  NSP_D=$p; ok "DLC Reign of the Warlock: $(basename "$p")";;
        error)    die "no puedo leer $(basename "$p"): $ids";;
        *)        say "$(basename "$p") no es de Diablo II: Resurrected ni de su DLC (título $ids): lo ignoro";;
      esac
    done < <(python3 -I "$SRC/dm/tools/nsp_ident.py" --keys "$KC" "$@" 2>&1)
  }
  [ ${#PK[@]} -eq 0 ] || clasifica "${PK[@]}"
  falta() {   # falta <variable> <qué>: si no se dio, lo pide (con terminal) o falla (desde el launcher)
    [ -z "${!1}" ] || return 0
    [ -z "${VORTEX_UI:-}" ] || die "falta $2"
    local f; f=$(pick '*.nsp' "$2"); [ -f "$f" ] || die "no existe: $f"; clasifica "$f"
    [ -n "${!1}" ] || die "$(basename "$f") no es $2"
  }
  if [ $NEED_X = 1 ]; then
    if [ $MODO = actualizar ]; then say "Tienes extraída la 1.0.34: no hace falta el juego base, solo la actualización"; NSP_B=-
    else falta NSP_B "el .nsp del JUEGO BASE"; fi
    case "$NSP_B" in *.xci|*.XCI) ;; *) falta NSP_U "el .nsp de la ACTUALIZACIÓN 1.0.35.0 (suele llevar v2293760)";; esac
  fi
  if [ $NEED_D = 1 ]; then
    falta NSP_D "el .nsp del DLC Reign of the Warlock (título 0100726014353001: este port necesita que tengas la expansión; vuélcala de tu Switch como el juego)"
    mkdir -p "$(dirname "$DLCOK")" && printf 'TITULO=0100726014353001\nNSP=%s\nFECHA=%s\n' "$(basename "$NSP_D")" "$(date -Iseconds)" > "$DLCOK" || die "no puedo guardar $DLCOK"
    ok "DLC Reign of the Warlock comprobado"
  fi
  if [ $NEED_X = 1 ] && [ $MODO = completo ] && [ -n "$NSP_U" ]; then
    [ "$(readlink -f "$NSP_B")" != "$(readlink -f "$NSP_U")" ] || die "has elegido el mismo .nsp dos veces"
  fi
  [ $NEED_X = 0 ] || [ $MODO = actualizar ] || [ "$free" -ge 20 ] || die "solo hay ${free} GB libres en $(readlink -f "$DATOS"); hacen falta ~20 GB (elige otro sitio con: bash run.sh --destino)"
  if [ $NEED_X = 0 ]; then :
  elif [ $MODO = actualizar ]; then
    say "Paso E — actualizando tu extracción 1.0.34 a la 1.0.35 (sin el juego base)"
    [ -n "$OLDNSP" ] && say "  1.0.34 de referencia: $OLDNSP"
    mkdir -p "$(dirname "$UPD")"
    python3 "$SRC/dm/linux/tools/nsp_update.py" --nsp "$NSP_U" --keys "$KC" --old-romfs "$OLDUPD/RomFS" \
      ${OLDNSP:+--old-nsp "$OLDNSP"} --out "$UPD" 2>&1 | tee "$KC.out" | tee -a "$LOG"; rc=${PIPESTATUS[0]}
    if [ $rc -ne 0 ]; then
      grep -q -i 'wrong version\|otro juego\|another game' "$KC.out" && die "esa actualización no es de Diablo II Resurrected"
      die "no se pudo actualizar desde la 1.0.34 (mira el mensaje de arriba). Alternativa: dale también el juego base: bash run.sh base.nsp actualización.nsp dlc.nsp prod.keys"
    fi
    # comprobación de versión como en la extracción normal
    [ "$(sha256sum "$UPD/ExeFS/main" | cut -c1-64)" = bfe6f4d733ca56b9ca52fdda108f33284337b63d8490d166acc06d63aa2b4b5a ] || {
      rm -rf "$UPD"; die "esa actualización no es la 1.0.35.0 (v2293760): actualiza el juego en tu Switch y vuelve a volcarla"; }
    ok "actualizado sin el juego base. La 1.0.34 sigue en $(readlink -f "$OLDUPD"): si ya no vas a usar la AppImage antigua, bórrala (solo libera ~0,7 GB: el resto se comparte)"
  else
  say "Paso E — extrayendo el juego de tus .nsp"
  ulimit -s unlimited 2>/dev/null || ulimit -s 524288 2>/dev/null   # la lectura BKTR de hactool es recursiva
  for intento in $(seq 1 30); do
    bash "$SRC/dm/tools/extract_game.sh" "$NSP_B" ${NSP_U:+"$NSP_U"} "$KC" 2>&1 | tee "$KC.out" | tee -a "$LOG"; rc=${PIPESTATUS[0]}
    out=$(cat "$KC.out")
    [ $rc -eq 0 ] && break
    bad=$(echo "$out" | grep -o '[A-Za-z0-9_]* in [^ ]* has the wrong length' | head -1 | cut -d' ' -f1)
    if echo "$out" | grep -q 'wrong version'; then
      die "esa actualización no es la 1.0.35.0. Esta versión del port necesita la 1.0.35.0 (v2293760): actualiza el juego en tu Switch y vuelve a volcarlo. Para la 1.0.34.0 usa la AppImage antigua (v1.0-r45)"
    fi
    [ -n "$bad" ] || die "la extracción falló (mira el mensaje de arriba: versión, claves o paquete)"
    say "hactool rechaza la clave '$bad' de tu prod.keys: la quito de la copia y lo reintento"
    grep -v "^[[:space:]]*$bad[[:space:]]*=" "$KC" > "$KC.n" && mv "$KC.n" "$KC"
  done
  [ $rc -eq 0 ] || die "la extracción sigue fallando tras quitar varias claves; prueba con otro prod.keys"
  fi
  rm -f "$KC" "$KC.out"
fi
UPD_GEN=$UPD
DATA=$UPD/RomFS/data
[ -f "$DATA/.build.config" ] || [ -f "$DATA/build.config" ] || die "falta .build.config en $DATA"
ok "juego 1.0.35.0 listo: $UPD"

# ---------------------------------------------------------------- 3. paquete
OUTP=$W/salida
say "Paso 3/6 — generando el paquete de importación (la primera vez puede tardar bastante: ~7.000 shaders)"
# huella del overlay que espera este código: si el paquete se hizo con otra, la app lo rechazaría → se regenera
SRCSHA=$(cd "$SRC" && python3 dm/ios/tools/overlay_contract.py --repo-root "$SRC" --header /tmp/vortex-ov.h >/dev/null 2>&1 && sed -n 's/.*DM_OVERLAY_SOURCE_SHA256 "\([0-9a-f]*\)".*/\1/p' /tmp/vortex-ov.h)
if grep -qx "TARGET=linux" "$OUTP/linux/dm/pack_info.txt" 2>/dev/null && grep -qx "PRODUCT=$P" "$OUTP/linux/dm/pack_info.txt" \
   && [ -f "$OUTP/linux/build-gen/dm_bright_levels.inc" ] && [ -n "$SRCSHA" ] && [ "$(cat "$OUTP/.overlay-sha" 2>/dev/null)" = "$SRCSHA" ]; then
  ok "ya estaba hecho (borra $OUTP para rehacerlo)"
else
  [ -d "$OUTP/linux/dm" ] && say "el código ha cambiado el overlay: regenero el paquete"
  (cd "$SRC" && python3 -u dm/tools/vortex_android.py --target linux "$UPD_GEN" "$OUTP") 2>&1 | tee -a "$LOG"
  [ "${PIPESTATUS[0]}" -eq 0 ] || die "falló la generación del paquete (mira el mensaje de arriba)"
  [ -n "$SRCSHA" ] && echo "$SRCSHA" > "$OUTP/.overlay-sha"
  ok "paquete en $OUTP/linux/dm"
fi

# ---------------------------------------------------------------- 4. comprobación
say "Paso 4/6 — comprobando la reescritura del juego"
RW=$DM_ROOT/build/cache/dm/out/$P-linux
[ -d "$RW" ] || die "no encuentro la reescritura en $RW"
fail=0
for m in main sdk; do
  r=$( (cd "$SRC" && LLVM_BIN=/usr/bin python3 dm/verify/structck.py "$RW" $m "$UPD_GEN/ExeFS/$m") 2>&1 | tee -a "$LOG" | grep '^STRUCT' | tail -1)
  echo "  $r"; [[ "$r" == *" OK "* ]] || fail=1
  r=$( (cd "$SRC" && python3 dm/verify/equiv.py "$RW" $m "$UPD_GEN/ExeFS/$m") 2>&1 | tee -a "$LOG" | grep '^EQUIV' | tail -1)
  echo "  $r"; [[ "$r" == *" OK "* ]] || fail=1
done
[ $fail -eq 0 ] || die "la comprobación NO ha salido OK. No sigas: pásame $LOG"
ok "reescritura correcta"

# ---------------------------------------------------------------- 5. AppImage
AI=
if [ -n "$PREBUILT" ]; then
  say "Paso 5/6 — comprobando la AppImage descargada: $(basename "$PREBUILT")"
  # Tiene que ser de esta misma versión: su programa lleva dentro la huella del overlay que acaba de generar el paso 3
  T=$(mktemp -d /tmp/vortex-ai.XXXXXX)
  (cd "$T" && chmod +x "$PREBUILT" 2>/dev/null; "$PREBUILT" --appimage-extract usr/bin/vortex-inferno >/dev/null 2>&1)
  EXE=$T/squashfs-root/usr/bin/vortex-inferno   # (en AppImage de versiones anteriores se llamaba d2r-mobile: esas no valen con este run.sh)
  if [ -n "$SRCSHA" ] && [ -f "$EXE" ] \
     && grep -aq "$SRCSHA" "$EXE" \
     && grep -aq "D2RARM-PORT-VERSION=$(head -1 "$SRC/dm/linux/PORT_VERSION" 2>/dev/null | tr -d '[:space:]')" "$EXE"; then
    AI=$PREBUILT; ok "es de esta versión: la uso (no compilo nada)"
  else
    say "esa AppImage no corresponde a este run.sh (baja los dos de la misma versión): compilo la mía"
  fi
  rm -rf "$T"
fi
if [ -z "$AI" ]; then
  say "Paso 5/6 — construyendo la AppImage (unos minutos)"
  DIST=$W/dist
  bash "$SRC/dm/linux/tools/build_appimage.sh" --gen "$OUTP/linux/build-gen" --out "$DIST" --runsh "$(readlink -f "$0")" 2>&1 | tee -a "$LOG"
  [ "${PIPESTATUS[0]}" -eq 0 ] || die "falló la construcción de la AppImage"
  # la de ESTA versión: en dist/ pueden quedar las de versiones anteriores | THIS version's: older ones may remain in dist/
  AI=$DIST/vortex-inferno-$P-aarch64.AppImage; [ -f "$AI" ] || die "no aparece la AppImage $(basename "$AI")"
  ok "$(basename "$AI")"
fi

# ---------------------------------------------------------------- 6. instalar
DEST=$HOME/Games/VorteX-Inferno
say "Paso 6/6 — dejándolo listo en $DEST"
mkdir -p "$GH" "$DEST" || die "no puedo crear $GH"
AIN="vortex-inferno-$P-aarch64.AppImage"
# Copia a un temporal y renombra: si esa AppImage está abierta ahora mismo (el launcher que lanzó esto), sigue funcionando
# Copy to a temporary name and rename: if that AppImage is running right now (the launcher that started this), it keeps working
if ! [ "$AI" -ef "$DEST/$AIN" ]; then
  cp -f "$AI" "$DEST/.$AIN.new" && chmod +x "$DEST/.$AIN.new" && mv -f "$DEST/.$AIN.new" "$DEST/$AIN" || die "no puedo copiar la AppImage a $DEST"
fi
chmod +x "$DEST/$AIN" 2>/dev/null
# nombre fijo que no cambia entre versiones: apunta Steam aquí una vez y no hay que tocarlo más.
# Enlace duro (el mismo archivo con dos nombres), no simbólico: el selector de archivos de Steam no muestra los simbólicos.
# vortex-inferno.AppImage es el nombre fijo; d2r-vortex.AppImage y D2RMobile.AppImage (los de versiones anteriores) se mantienen para que los
# accesos de Steam que ya apuntan ahí sigan funcionando (~/Games/D2R queda como enlace a ~/Games/VorteX-Inferno). Quitarlos dentro de una o dos versiones.
# fixed name, plus the old names so existing Steam shortcuts keep working (~/Games/D2R is a symlink to ~/Games/VorteX-Inferno)
for FIX in vortex-inferno.AppImage d2r-vortex.AppImage D2RMobile.AppImage; do
  if ! [ "$DEST/$AIN" -ef "$DEST/$FIX" ]; then
    { ln -f "$DEST/$AIN" "$DEST/.$FIX.new" 2>/dev/null || cp -f "$DEST/$AIN" "$DEST/.$FIX.new"; } \
      && mv -f "$DEST/.$FIX.new" "$DEST/$FIX" || die "no puedo crear $DEST/$FIX"
  fi
done
# las AppImage numeradas de versiones anteriores ya no sirven con el paquete nuevo | older numbered AppImages no longer match the new pack
for f in "$DEST"/D2RMobile-*-aarch64.AppImage "$DEST"/d2r-vortex-*-aarch64.AppImage "$DEST"/vortex-inferno-*-aarch64.AppImage; do
  [ -f "$f" ] && ! [ "$f" -ef "$DEST/$AIN" ] && rm -f "$f" && say "quito $(basename "$f") (versión anterior)"
done
rm -rf "$GH/dm"; cp -a "$OUTP/linux/dm" "$GH/dm" || die "no puedo copiar el paquete"
# Los 8 GB del juego no se copian: la app los lee donde están (sirve también si están en la SD)
if [ -d "$GH/data" ] && [ -n "$(ls -A "$GH/data" 2>/dev/null)" ]; then
  ok "ya hay una carpeta data en $GH: la uso"
else
  echo "DM_GAME_DATA=$(readlink -f "$DATA")" >> "$GH/dm/env"
  ok "datos del juego: se leen desde $(readlink -f "$DATA") (no borres esa carpeta)"
fi
mkdir -p "$(dirname "$CFG")" && printf 'DESTINO=%s\nDM_HOME=%s\nDATOS=%s\n' "$DESTINO" "$GH" "$(readlink -f "$DATOS")" > "$CFG" || die "no puedo guardar $CFG"
# acceso directo en el menú de aplicaciones
mkdir -p "$HOME/.local/share/applications"; rm -f "$HOME/.local/share/applications/d2r-mobile.desktop"
cat > "$HOME/.local/share/applications/vortex-inferno.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=VorteX Inferno
Exec="$DEST/vortex-inferno.AppImage"
Path=$DEST
Icon=applications-games
Categories=Game;
Terminal=false
EOF
echo
ok "¡Listo!"
echo "   Abrir:   $DEST/vortex-inferno.AppImage   (o «VorteX Inferno» en el menú de aplicaciones)"
echo "   Steam:   apunta el acceso a $DEST/vortex-inferno.AppImage (ese nombre no cambia entre versiones; d2r-vortex.AppImage y D2RMobile.AppImage siguen valiendo)"
echo "   Partidas: $GH/save"
echo "   Si falla: $GH/boot.log"
echo "   Android: bash \"$SRC/dm/linux/tools/android_pack.sh\"   (prepara el paquete para el APK de VorteX Inferno)"
exit 0
