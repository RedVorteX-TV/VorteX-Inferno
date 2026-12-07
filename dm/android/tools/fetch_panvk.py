#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
# VorteX Inferno — driver PanVK (Mesa, Vulkan para GPU Mali) que va dentro del APK.
# Descarga el paquete de AdrenoTools de una versión FIJA de panvk-kbase-android (Mesa PanVK sobre el driver mali_kbase de Android),
# comprueba su SHA256 y lo deja en <assets>/vk_builtin/panvk/ (meta.json + libvulkan_panfrost.so) junto con su aviso de licencia.
# El binario no se guarda en el repositorio: se baja al compilar (y se guarda en caché). El launcher lo copia a files/vk_drivers/ y lo usa
# por defecto en las GPU Mali (VkDrivers.java). Para actualizarlo: cambiar TAG, ZIP y SHA256 a los de una versión nueva.
# Sin red o con DM_NO_PANVK=1 se compila sin él (el selector sigue aceptando paquetes a mano).
# Bundled PanVK driver (Mesa Vulkan for Mali GPUs): downloads a PINNED AdrenoTools package of panvk-kbase-android, checks its SHA256 and
# puts it in <assets>/vk_builtin/panvk/ with its licence notice. Not stored in the repo. Update by changing TAG, ZIP and SHA256.
# Usage: fetch_panvk.py <assets dir> [cache dir]
import hashlib, io, json, os, sys, urllib.request, zipfile

REPO = "zenithblue-oss/panvk-kbase-android"
TAG = "panvk-kbase-v26.3.1"
ZIP = "Mesa-PanVK-Android-v26.3.1-795ca7ff-adrenotools.zip"
SHA256 = "7e2e9987bbebefb06f52b2570e61e6208503d4d3a10a395b97aea9b6e1fad9e4"
URL = f"https://github.com/{REPO}/releases/download/{TAG}/{ZIP}"

NOTICE = f"""Mesa PanVK (Vulkan driver for Arm Mali GPUs), as built by panvk-kbase-android
Source: https://github.com/{REPO} (release {TAG}, package {ZIP}, SHA256 {SHA256})
Mesa: https://gitlab.freedesktop.org/mesa/mesa

VorteX Inferno ships this driver unmodified. It is used by default on Mali GPUs and can be replaced or turned off in the launcher
(Graphics driver). Mesa is distributed mainly under the MIT licence (some parts under other permissive licences, see Mesa's docs/license
and LICENSES/); the panvk-kbase-android build and packaging scripts are MIT-licensed. The driver includes Arm Mali kbase kernel UAPI
headers under GPL-2.0 WITH Linux-syscall-note (a userspace exception). Full texts: https://github.com/{REPO}/tree/main/LICENSES

MIT License

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the
"Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish,
distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to
the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF
MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY
CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE
SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
"""


def main():
    if len(sys.argv) < 2:
        sys.exit("uso | usage: fetch_panvk.py <assets dir> [cache dir]")
    assets = sys.argv[1]
    cache = sys.argv[2] if len(sys.argv) > 2 else os.path.join(os.path.expanduser("~"), ".cache", "vortex-inferno")
    if os.environ.get("DM_NO_PANVK") == "1":
        print("[panvk] DM_NO_PANVK=1: sin driver integrado | no bundled driver")
        return
    os.makedirs(cache, exist_ok=True)
    cz = os.path.join(cache, ZIP)
    data = open(cz, "rb").read() if os.path.isfile(cz) else None
    if data is None or hashlib.sha256(data).hexdigest() != SHA256:
        try:
            with urllib.request.urlopen(URL, timeout=120) as r:
                data = r.read()
        except Exception as e:
            print(f"[panvk] AVISO | WARNING: no se pudo descargar | could not download {URL}: {e} — APK sin driver integrado | APK without bundled driver")
            return
        if hashlib.sha256(data).hexdigest() != SHA256:
            sys.exit(f"[panvk] SHA256 distinto | mismatch: {ZIP}")
        with open(cz + ".tmp", "wb") as f:
            f.write(data)
        os.replace(cz + ".tmp", cz)
    z = zipfile.ZipFile(io.BytesIO(data))
    meta = json.loads(z.read("meta.json"))
    lib = meta["libraryName"]
    out = os.path.join(assets, "vk_builtin", "panvk")
    os.makedirs(out, exist_ok=True)
    meta["name"] = "Mesa PanVK " + meta.get("packageVersion", "")
    meta["vxBuiltin"] = TAG
    with open(os.path.join(out, "meta.json"), "w") as f:
        json.dump(meta, f, indent=1)
    with open(os.path.join(out, lib), "wb") as f:
        f.write(z.read(lib))
    lic = os.path.join(assets, "licenses")
    os.makedirs(lic, exist_ok=True)
    with open(os.path.join(lic, "Mesa-PanVK-NOTICE.txt"), "w") as f:
        f.write(NOTICE)
    print(f"[panvk] {meta['name']} ({lib}, {len(z.read(lib)) >> 20} MB) → {out}")


if __name__ == "__main__":
    main()
