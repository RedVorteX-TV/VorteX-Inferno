#!/bin/bash
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
# Genera el instalador todo en uno (run_1035.sh): installer_head.sh + el código de este commit empaquetado al final.
# Uso: dm/linux/tools/make_installer.sh [salida]       (por defecto ./run_1035.sh; requiere un árbol git sin cambios)
# Builds the all-in-one installer: installer_head.sh + this commit's source appended as a payload.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd); ROOT=$(cd "$HERE/../../.." && pwd); OUT=${1:-$PWD/run_1035.sh}
[ -z "$(git -C "$ROOT" status --porcelain)" ] || { echo "hay cambios sin confirmar: el instalador lleva el código del commit" >&2; exit 1; }
T=$(mktemp); git -C "$ROOT" archive --format=tar --prefix=vortex-inferno-linux-arm64/ HEAD | gzip -9 > "$T"
ID=$(sha256sum "$T" | cut -c1-12)
{ cat "$HERE/installer_head.sh"; echo "__PAYLOAD_ID__=$ID"; echo "__PAYLOAD_BELOW__"; cat "$T"; } > "$OUT"; rm -f "$T"; chmod +x "$OUT"
echo "$OUT ($(du -h "$OUT" | cut -f1))"
