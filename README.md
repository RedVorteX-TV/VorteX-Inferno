# D2R Vortex

**Diablo II: Resurrected (the Nintendo Switch release with the Reign of the Warlock expansion) running natively on Linux ARM64 handhelds — such as the AYN Odin 3 with ArmadaOS — and on Android ARM64, using your own game files.**

D2R Vortex is a fork of [d2r-mobile](https://github.com/jhaizhou-ops/d2r-mobile) (jhaizhou-ops, MIT license). It keeps d2r-mobile's compatibility layer and adds Linux ARM64 support, game update 1.0.35, experimental multiplayer over a local network or VPN, and several gameplay features.

Español: [README.es.md](README.es.md) · Project YouTube channel: [RedVorteX-TV](https://youtube.com/@redvortex-tv)

> **This is not an official product and it contains nothing from the game.** You need your own copy of the Switch release (base game + update 1.0.35) and your own keys (`prod.keys`) dumped from your console. See [Legal](#legal).

---

## What it is

- **The game's own ARM64 program runs directly** on the device, with no CPU emulation. The Switch, the Odin 3 and Android phones use the same kind of processor; only the few instructions that cannot run as they are outside a Switch are rewritten.
- **The services the game expects** (file system, graphics, audio, controllers) come from a small *host*. The Switch graphics API (NVN) is reimplemented on top of **Vulkan**.
- **Nothing from the game is in this repository, the AppImage or the APK.** On your device, from your files, you generate an *import pack* (the rewritten game program, translated shaders, the interface overlay). That pack is game content: it is for you only.

## What D2R Vortex adds on top of d2r-mobile

| Feature | Details |
|---|---|
| **Linux ARM64 (AppImage)** | A port for glibc-based ARM64 distros, aimed at ArmadaOS on the AYN Odin 3 / Thor. Its own controller-friendly launcher: game and voice language, resolution, 3D quality, frame cap, dead zone, button glyphs and multiplayer. |
| **No-terminal install** | From the launcher ("Prepare the game") or with `run_1035.sh`: pick your `.nsp` files and your `prod.keys`, and it extracts, builds the pack, verifies it and installs it. |
| **Game 1.0.35 (3.4.95035)** | The whole port has been migrated to the latest update. If you already extracted 1.0.34, the 1.0.35 update NSP is enough (no base game needed). |
| **Multiplayer (experimental)** | One device hosts and another joins, over the local network or a VPN such as Tailscale or ZeroTier. Automatic list of games on the local network, plus a manual address. Linux ↔ Linux and Linux ↔ Android. Details: [docs/MULTIJUGADOR.md](docs/MULTIJUGADOR.md) (Spanish). |
| **Transmog with dyes** | An *Appearance* tab at Charsi: change how an equipped item looks and dye it with a gem. Unlocked in each difficulty with the Horadric Malus quest. |
| **Unsocketing** | Ral + Town Portal scroll in the cube with the item empties its sockets without destroying what was in them. |
| **Item comparison** | The tooltip shows how your stats change (FCR, FHR, IAS, resistances, life, mana, skills, requirements…) if you equip that item. On a controller, **X** in the inventory locks the comparison. |
| **Android with its own launcher** | Game language, multiplayer (host / join / game list) and a link to the channel. Installs next to D2R Mobile without replacing it. |

Transmog, unsocketing and item comparison come from [D2R-Rakanishu](#credits) (N1v0k, MIT). They are adapted to 1.0.35, without the combat simulator or the gear advice, and their texts follow the language picked in the launcher.

### What it keeps from d2r-mobile

Full touch controls and controller support, the 100-level Greater Rift, Boss Rush, Elysium mode and the Kill Board, the Chronicle stash, Trove and Pouch, auto-pickup, the loot filter, the runeword helper, auto-potions, save export / import and six languages (English, Spanish, Chinese, Russian, Korean and Portuguese).

## Supported versions

| | Status | Requirements |
|---|---|---|
| **Linux ARM64** (ArmadaOS and other glibc distros) | Main target; tested on the AYN Odin 3 | Vulkan GPU (Mesa / Turnip), ~20 GB free to install (~9 GB once installed) |
| **Android ARM64** | Experimental | Android 12 or newer, Vulkan 1.1, ~10 GB free |
| **Game** | Required | Switch release **1.0.35** (`v2293760`, game 3.4.95035) + base game |

- **1.0.34** only works with the previous Linux port release, which stays as it is and **is no longer maintained**. Everything new targets 1.0.35.
- For **multiplayer**, every player must run **the same D2R Vortex version** (Linux and Android from the same release). The host refuses the connection when the game version or the multiplayer protocol version differ; other differences between releases are not detected and can cause problems.
- d2r-mobile's other systems (iOS, macOS, HarmonyOS) are **not supported** in this fork.

## Installing on Linux (Odin 3 with ArmadaOS)

1. From *Releases*, download `run_1035.sh` and `d2r-vortex-…-aarch64.AppImage` and put them in the same folder.
2. Put your files on the device: the base game (`.nsp`), the 1.0.35 update (`.nsp`) and your `prod.keys`.
3. Run:
   ```sh
   bash run_1035.sh --appimage=d2r-vortex-3.4.95035-r46-aarch64.AppImage
   ```
   Or just open the AppImage: if the game is not prepared yet, the launcher shows **"Prepare the game"** and does everything while you pick the files with the controller.
4. It ends up installed at `~/Games/D2R/d2r-vortex.AppImage`, with an entry in the application menu (also usable to add it to Steam).

**Coming from 1.0.34:** the installer finds your previous extraction and only asks for the 1.0.35 update.

More about the Linux port (how it works, building it yourself, known issues): [dm/linux/README.md](dm/linux/README.md).

## Installing on Android

The Android pack is made from the Linux one, so the easiest way is to make it on the Odin itself (or any Linux ARM64 machine with D2R Vortex installed):

1. Install D2R Vortex for Linux, **the same version** as the APK (previous section).
2. On Linux, run:
   ```sh
   bash ~/d2r-build/src/dm/linux/tools/android_pack.sh
   ```
   It rewrites the game program for Android and puts an `S2X` folder with the pack and your game files (~9 GB) on the SD card, or in `~/D2R-Vortex-Android` if there is no card.
3. On Android, copy the whole `S2X` folder into **Download** (you get `Download/S2X/D2R Mobile/…`).
4. Install `D2RVortex-android.apk`, open it and grant it access to all files. The first time it imports the pack (a couple of minutes). After that you can delete `Download/S2X/D2R Mobile/android`.

You can also make the pack on a PC with `dm/tools/d2rm_android.py` (needs Python, the .NET SDK and the Vulkan tools): see [dm/android/README.md](dm/android/README.md).

## Multiplayer

- **Host:** your game listens on TCP port **4000** and announces itself on the local network (UDP 4001).
- **Join:** pick the game from the local network list, or type `IP:port`. It also works over Tailscale or ZeroTier, with no ports to open on the router.
- For now **one guest joins at a time**. The host saves the guest's character and sends it back, so what you get in their game stays on your character.
- On Android, while hosting, do not leave the app or turn the screen off: Android suspends it and the others get disconnected.

Protocol and technical details: [docs/MULTIJUGADOR.md](docs/MULTIJUGADOR.md).

## Building from source

- **Linux (AppImage):** `dm/linux/tools/build_appimage.sh` (see [dm/linux/README.md](dm/linux/README.md)). The all-in-one installer is made with `dm/linux/tools/make_installer.sh`.
- **Android (APK):** `gradle -p dm/android :app:assembleDebug` with SDK 36 and NDK 29 (see [dm/android/README.md](dm/android/README.md)).

Some tools shared by Linux and Android (the overlay generator, the touch controls) still live in `dm/ios/`, a name inherited from d2r-mobile. The folder no longer contains any iOS app code.

## Credits

- **[d2r-mobile](https://github.com/jhaizhou-ops/d2r-mobile)** by jhaizhou-ops and its contributors (MIT): the compatibility layer, the host, the controls, the game modes and almost everything that makes this project work. Among them, **@yyan160** (the Android port), **@biglawine** (the NVN→Vulkan engine) and **@vickwv**.
- **D2R-Rakanishu** by **N1v0k** (MIT): transmog with dyes, unsocketing and item comparison.
- Third-party software bundled or used: Ryujinx (shader translator, MIT), deko3d (zlib), nvn.h (MIT), libdeflate (MIT), bcdec (MIT/Unlicense), FLIP (BSD-3), Capstone, Unicorn, hactool and the rest listed in [docs/DEPENDENCIES.md](docs/DEPENDENCIES.md).
- The icon is based on d2r-mobile's, with its text set in the Cinzel typeface (SIL Open Font License).
- Linux port, 1.0.35 migration, multiplayer and Android launcher: **RedVorteX-TV** ([YouTube channel](https://youtube.com/@redvortex-tv)).

## Legal

**You must own the game, including the Reign of the Warlock expansion.** D2R Vortex is an independent, non-commercial project. It is not affiliated with, endorsed by or sponsored by Blizzard Entertainment or Nintendo. Diablo and Blizzard Entertainment are trademarks of Blizzard Entertainment, Inc.; Nintendo Switch is a trademark of Nintendo.

This repository, the AppImage and the APK contain no game files or keys and link to no download of them. Use it only with a copy you own and with keys dumped from your own console. The pack you generate contains game content: do not share it.

## License

MIT, like d2r-mobile. See [LICENSE](LICENSE).
