# Linux ARM64 port (AppImage) — ArmadaOS and other ARM64 distributions

Español: [README.es.md](README.es.md)

This folder adds a third "Android-like" platform: **ARM64 Linux with glibc**, packaged as an **AppImage**. The main target is **ArmadaOS** (Fedora bootc + Mesa) on Snapdragon handhelds such as the **AYN Odin 3 / Thor and Retroid Pocket Nova**, but it works on any ARM64 Linux with Vulkan 1.1 and glibc ≥ 2.36.

As on Android, the AppImage **contains no game content**. You make an *import pack* from **your own Switch 3.4.95035 files** and put it next to the AppImage.

> **Status: experimental.** It compiles and links for aarch64 (`--no-undefined`). Start-up was exercised under emulation: the glibc thread-slot probe, path discovery and the import pack checks work. **It has not yet run with real game files or on a real device.** If it fails, start with `boot.log` (see below).

## How it works

The game code (Switch NSO modules) is ARM64 and runs natively; only the platform layer differs from Android:

| Part | Android | Linux (this port) |
|---|---|---|
| Game rewrite (`patch_nso.py`) | `DM_TARGET=android`: slot base = `[tpidr_el0-8]` (bionic) | **`DM_TARGET=linux`**: slot base = `tpidr_el0` (glibc keeps `pthread` key values at a fixed negative offset) |
| Loader (`host/loader.c`) | probes bionic's key table | **probes glibc's `struct pthread`** (offset measured and re-checked at start-up; keys are created in a constructor so they stay < 32) |
| Window / input | Java Activity + JNI | **SDL2** (`main_linux.c`): X11, Wayland or gamescope; controllers, keyboard, touch |
| Presentation | `vulkan_present.cpp` (ANativeWindow) | **`vulkan_present_linux.cpp`**: same code, surface from `SDL_Vulkan_CreateSurface` |
| Audio | AAudio | **SDL2 audio** (PipeWire / PulseAudio / ALSA) |
| Shaders, overlay, `derived.tsv` | Android pack | **the same** (the Linux pack only differs in `out/`) |

The Switch release is a controller game and handhelds have built-in controllers, so Linux uses the **controller layout** by default. Touch still reaches the game.

## Step 1 — Make the import pack (on a computer with your files)

Same requirements as the Android pack (Python 3.9+ with `pillow numpy lz4 capstone unicorn`, the .NET SDK, `spirv-opt`/`spirv-val`/`glslc` from the Vulkan SDK); the tool lists anything missing.

```sh
python3 dm/tools/vortex_android.py --target linux <Switch 3.4.95035 Update folder> <output>
```

It writes `<output>/linux/dm/` (**the pack**: game content, keep it to yourself) and `<output>/linux/build-gen/` (stand-in tables for building the AppImage: table sizes only, no game content).

Optional but strongly recommended — check the rewrite offline (Unicorn emulation):

```sh
OUT=~/dm-work/build/cache/dm/out/$(head -1 dm/PRODUCT)-linux
for m in main sdk; do
  LLVM_BIN=/usr/bin python3 dm/verify/structck.py "$OUT" $m "<Update>/ExeFS/$m"
  python3 dm/verify/equiv.py "$OUT" $m "<Update>/ExeFS/$m"
done
```

Both must end in `OK`.

## Step 2 — Build the AppImage

- **Docker** (Windows, macOS, any x86_64 Linux): `dm/linux/docker/build.sh <output>/linux/build-gen ./dist`
- **Debian / Ubuntu x86_64** (clang + lld cross build): `sudo apt install clang lld llvm cmake pkg-config python3 python3-pil squashfs-tools curl`, then `dm/linux/tools/build_appimage.sh --gen <output>/linux/build-gen --out ./dist` (downloads a Debian 12 ARM64 sysroot, ~90 MB, the first time)
- **Native ARM64** (e.g. `distrobox create -i debian:bookworm` on the handheld): install `clang lld cmake pkg-config python3 python3-pil libsdl2-dev libvulkan-dev squashfs-tools curl file`, then the same command

Result: `dist/vortex-inferno-<code>-aarch64.AppImage`. The script downloads the AppImage `type2-runtime` (aarch64) from GitHub; offline, pass it with `--runtime <file>`. `--appdir-only` stops at the `AppDir` (plus a `.tar.gz`).

## Step 3 — Install on the handheld

Portable layout (recommended, e.g. on the SD card):

```
vortex-inferno-<code>-aarch64.AppImage
VorteX Inferno/
  dm/      ← <output>/linux/dm  (import pack)
  data/    ← your Switch RomFS/data (the .data files and .build.config)
```

Without a `VorteX Inferno` folder next to the AppImage, the one in `~/.config/vortex-inferno/ubicacion` or `~/Games/VorteX-Inferno/VorteX Inferno/` is used, else `~/.local/share/vortex-inferno/` (same `dm/` + `data/` layout); `DM_HOME=/path` sets it explicitly. `save/`, `temp/`, `romfs/` (links) and `boot.log` are created there.

## Step 4 — Play

Desktop mode: `chmod +x` and double-click. Game Mode (Steam / gamescope): from desktop mode, Steam → *Add a Non-Steam Game* → pick the AppImage; variables go in the launch options, e.g. `DM_PAD_GLYPH=xbox %command%`.

A launcher screen comes up first: resolution (720p / 900p / 1080p), 3D quality, FPS limit (60 / 30), stick deadzone, button icons, interface (controller / touch) and fullscreen or window; it works with the d-pad or stick, A, Start or touch, and remembers the choices in `launcher.cfg` in the data folder. With "Show at startup" off, hold **Select** while opening the AppImage to see it again; `DM_NO_LAUNCHER=1` skips it. Variables set in Steam launch options take precedence.

Controllers map by label, as on Android. Keyboard: arrows = d-pad, WASD = left stick, IJKL = right stick, Enter/Space = A, Esc/Backspace = B, E = X, Q = Y, 1/3 = L/R, Z/C = ZL/ZR, P = +, Tab = −, F11 = fullscreen; the left mouse button acts as one finger. Character names use `kdialog` or `zenity` when available, otherwise the initial text or `DM_LINUX_NAME` (default "Nephalem").

Environment variables: `DM_HOME`, `DM_GAME_DATA`, `DM_WINDOWED=1`, `DM_PAD_GLYPH=switch|xbox|ps`, `DM_PAD_DEADZONE=<percent>` (stick deadzone, default 15), `DM_VOICE=auto|es|en` (voices: follow the text, Spanish when your files include them, or English), `DM_GAME_LANG=<n>` (game language, text and voices: 0 English, 2 Spanish, 10 Latin American Spanish, 12 Portuguese, 7 Russian, 5 Korean, 8 Chinese), `DM_LINUX_TOUCH=1`, `DM_LINUX_NAME`, `DM_LINUX_NO_DIALOG=1`, `DM_VK_DEVICE=<n>`, `DM_BUNDLED_SDL=1`, `DM_AUDIO=0`, `DM_3D_SCALE`, `DM_ANDROID_RES`, `DM_NATIVE_RES=1`, `DM_LINUX_FOCUS_PAUSE=1` (see the Spanish README for the table). Any Android `DM_*` switch can also go in `dm/env`, one `KEY=value` per line.

## Troubleshooting

Read `<data folder>/boot.log` (also printed to the terminal). "pack_info TARGET=android" means you copied the Android pack; "PRODUCT=… this AppImage = …" means pack and AppImage come from different source versions; Vulkan errors: check `vulkaninfo --summary` (Adreno should show Mesa's Turnip driver).

Changes outside this folder: `tools/patch_nso.py` (`linux` target), `tools/vortex_android.py` (`--target linux`), `host/loader.c` (glibc slots), `host/hle_audio.c` (SDL), `host/dm.h`, `host/dm_derived_rt.h`, `android/compat/` (glibc), `verify/structck.py` and `verify/equiv.py` (check the `linux` target), and three `#if`s in `gfx/`.

## Preparing the game from the AppImage

When the AppImage carries its `run.sh` (`build_appimage.sh --runsh`) and finds no import pack, the launcher opens a **Prepare game** screen: pick the base `.nsp`, the update `.nsp`, the **Reign of the Warlock DLC** `.nsp` and your `prod.keys` with the controller (it looks in your home folder and on the SD card), and it runs that `run.sh` without a terminal, showing its progress. When done it opens the AppImage installed in `~/Games/VorteX-Inferno`. `DM_RUNSH=<path>` uses another `run.sh` (testing).

**The Reign of the Warlock DLC is required.** On Switch it is only the expansion pass (a small `.nsp`, title `0100726014353001`; the content already ships in the base game), but you need it: `run.sh` asks for it with the game and checks it from the inside with `dm/tools/nsp_ident.py` (it reads the headers with your `header_key`), so the `.nsp` files can come in any order (`bash run.sh base.nsp update.nsp dlc.nsp prod.keys`). It is recorded in `~/dm-work/data/switch/3.4.95035/dlc-warlock.ok`; if the game was already extracted before this check, it is not asked again (it could not have been extracted without your `.nsp` files) and it is recorded as `PREVIA=1`.

**When the AppImage is updated** your files are not asked for again. If the game pack is from another version (the overlay fingerprint, `DM_OVERLAY_SOURCE_SHA256`, changed), the launcher notices and rebuilds just the pack from the already-extracted game (`prepare_ui` mode 2), showing "New version: rebuilding the game pack, no need to pick your files".

## Install location

`run.sh` asks the first time where to install (internal storage or a drive mounted under `/run/media`, `/media` or `/mnt`); `bash run.sh --destino` asks again and `--destino=<mount point>|interna` sets it directly. The extracted game data always goes to the destination (`<dest>/VorteX-Inferno/datos`, linked from `~/dm-work/data`); the pack and saves too when the drive is ext4/btrfs/xfs/f2fs (`<dest>/VorteX-Inferno/VorteX Inferno`). The AppImage always stays in `~/Games/VorteX-Inferno`. The choice is saved in `~/.config/vortex-inferno/ubicacion` (the app reads it to find its folder). Changing the destination moves what was there, saves included. In the launcher, Select opens the same choice.

## Coming from D2R Mobile / D2R Vortex

Installs made with earlier versions are renamed on their own the first time the new AppImage opens (AppRun runs `migrar_nombre.sh`; `run.sh` runs it too): `~/Games/D2R` → `~/Games/VorteX-Inferno`, the `D2R Vortex` / `D2R Mobile` folder → `VorteX Inferno`, `<SD>/D2R` → `<SD>/VorteX-Inferno`, `~/.config/d2r-mobile` → `~/.config/vortex-inferno`, `~/d2r-build` → `~/vortex-inferno-build` and the `d2r` container → `vortex-inferno`. Everything is renamed in place (nothing is copied) and each old name is left as a symlink to the new one, so Steam shortcuts to `~/Games/D2R/d2r-vortex.AppImage` or `D2RMobile.AppImage` keep working. Saves are backed up first to `~/.config/vortex-inferno/copias/` and checked afterwards; the log is `~/.config/vortex-inferno/migracion.log`.

## Exporting and importing saves

In the launcher, **Y** (or P on a keyboard) opens *Partidas*. **Export** copies the whole saves folder to `D2R Partidas/save-export/<date-time>/` on internal storage or the SD. **Import** looks for backups in your home folder and on the SD (exported here or by the Android version, or a plain folder with characters) and **adds** what is missing: characters with a name already taken are left alone, an existing shared stash is merged when opened in game, and the Elysium list is set only for the imported characters. The rules are those of Android's `SaveTransfer.java` (`dm/linux/save_transfer.c`), so backups move between Android and Linux.

## Features from Rakanishu

Since port version 8 (game 1.0.35) three features come from Rakanishu by N1v0k (MIT license, like this project). Their texts follow the language chosen in the launcher:

- **Transmog with dyes**: an *Appearance* tab at Charsi, unlocked in each difficulty by bringing her the Horadric Malus (Tools of the Trade).
- **Unsocketing**: Ral + Town Portal scroll in the cube with the item empties its sockets without destroying the contents.
- **Item comparison** in the tooltip (stats, skills, requirements); on a controller, **X** in the inventory locks or releases it. Rakanishu's combat simulator and gear advice are not included.
