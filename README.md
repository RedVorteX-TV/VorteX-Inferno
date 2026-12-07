# VorteX Inferno

**Diablo II: Resurrected (the Nintendo Switch release with the Reign of the Warlock expansion) running natively on Linux ARM64 handhelds — such as the AYN Odin 3 with ArmadaOS — and on Android ARM64, using your own game files.**

VorteX Inferno is a fork of the mobile port by [jhaizhou-ops](https://github.com/jhaizhou-ops) (MIT license), the "original project" below. It keeps its compatibility layer and adds Linux ARM64 support, game update 1.0.35, experimental multiplayer for up to 8 players (local network, VPN or Internet, with no servers), a controller-friendly launcher and several gameplay features.

Español: [README.es.md](README.es.md) · Project YouTube channel: [RedVorteX-TV](https://youtube.com/@redvortex-tv) (Android consoles, handhelds and game ports)

> **This is not an official product and it contains nothing from the game.** You need your own copy of the Switch release (base game + update 1.0.35) and your own keys (`prod.keys`) dumped from your console. See [Legal](#legal).

<p align="center"><img src="docs/images/launcher_game_en.png" width="720" alt="VorteX Inferno launcher, Game tab"></p>

---

## What it is

- **The game's own ARM64 program runs directly** on the device, with no CPU emulation. The Switch, the Odin 3 and Android phones use the same kind of processor; only the few instructions that cannot run as they are outside a Switch are rewritten.
- **The services the game expects** (file system, graphics, audio, controllers) come from a small *host*. The Switch graphics API (NVN) is reimplemented on top of **Vulkan**.
- **Nothing from the game is in this repository, the AppImage or the APK.** On your device, from your files, you generate an *import pack* (the rewritten game program, translated shaders, the interface overlay). That pack is game content: it is for you only.

<p align="center"><img src="docs/images/how_it_works_en.svg" width="900" alt="How it works: your files, Prepare the game on your device, import pack, play"></p>

## What VorteX Inferno adds on top of the original project

| Feature | Details |
|---|---|
| **Linux ARM64 (AppImage)** | A port for glibc-based ARM64 distros, aimed at ArmadaOS on the AYN Odin 3 / Thor. Its own launcher, usable with a controller, keyboard or touch, with two tabs: **Game** (game and voice language, resolution, 3D quality, frame cap, **FPS counter**, dead zone, **controller rumble**, button glyphs, window, updates) and **Multiplayer**. Switch tabs with R1 / L1. On-screen keyboard for names and passwords, and a notice when a new version is out. |
| **No-terminal install** | On Linux from the AppImage itself ("Prepare the game" in the launcher, the installer is inside it), and on Android from the app itself: pick your `.nsp` files (base game, 1.0.35 update and Reign of the Warlock DLC) and your `prod.keys`, and it extracts, builds the pack, verifies it and installs it. |
| **Game 1.0.35 (3.4.95035)** | The whole port has been migrated to the latest update. If you already extracted 1.0.34, the 1.0.35 update NSP is enough (no base game needed). |
| **Multiplayer (experimental)** | From **2 to 8 players** (4 by default). Games with a name, minimum character level and optional password. Join from the local network list (difficulty filter and search by name), with an address (Tailscale, ZeroTier) or over the Internet with a **game code**, with no servers. Linux and Android play together. Details: [docs/MULTIJUGADOR.md](docs/MULTIJUGADOR.md) and [docs/ONLINE.md](docs/ONLINE.md) (Spanish). |
| **Controller rumble and FPS counter** | The game's own rumble (spells, hits, damage taken), as on console, on Linux and Android (on Android the controller vibrates if it has motors, otherwise the console or phone); and an on-screen counter of the real FPS. Both can be turned on or off in the launcher. |
| **Chronicle: keep the best copy** | When you deposit a unique or set item you already have in the Chronicle, the two are compared first: by hand you get a notice with how many rolls are better and worse, and depositing it again swaps them; the Deposit button only swaps when the new one is better in everything and leaves the doubtful ones for you to choose. |
| **Shared stash per character type** | Elysium and normal characters each have their own shared stash (and their own Chronicle), so Elysium loot does not reach normal characters. Nobody loses what they had: the usual stash stays with the character type already in your save (any Elysium character → theirs; only normal characters → the normals') and the other type starts with an empty one. It is decided once and never changes. |
| **Transmog with dyes** | An *Appearance* tab at Charsi: change how an equipped item looks and dye it with a gem. Unlocked in each difficulty with the Horadric Malus quest. |
| **Unsocketing** | Ral + Town Portal scroll in the cube with the item empties its sockets without destroying what was in them. |
| **Item comparison** | The tooltip shows how your stats change (FCR, FHR, IAS, resistances, life, mana, skills, requirements…) if you equip that item. On a controller, **X** in the inventory locks the comparison. |
| **Android with its own launcher** | The same two tabs and options as on Linux, including the whole multiplayer. Prepares the game on the phone itself from your files (no PC), with a button to turn the screens off while it works and a sound when it is done. In the system language (English, Spanish, Portuguese, French, German, Italian, Russian, Polish, Korean, Japanese, Chinese). Controller rumble and FPS counter, choice of **graphics driver** on Adreno GPUs (for example Mesa Turnip) and **bundled Mesa PanVK** for Mali GPUs, diagnostics sharing and bug reports on GitHub, and new-version notice. |

Transmog, unsocketing and item comparison come from [Rakanishu](#credits) (N1v0k, MIT). They are adapted to 1.0.35, without the combat simulator or the gear advice, and their texts follow the language picked in the launcher.

### What it keeps from the original project

Full touch controls and controller support, the 100-level Greater Rift, Boss Rush, Elysium mode and the Kill Board, the Chronicle stash, Trove and Pouch, auto-pickup, the loot filter, the runeword helper, auto-potions, save export / import and six languages (English, Spanish, Chinese, Russian, Korean and Portuguese).

## The launcher

The same launcher on Linux and Android (on Android with the system's own controls). These screenshots are from Linux:

| Multiplayer: host a game | Multiplayer: join a game |
|---|---|
| <img src="docs/images/launcher_host_en.png" alt="Host a game: name, minimum level, maximum players, password, open to the Internet"> | <img src="docs/images/launcher_join_en.png" alt="Join a game: difficulty filter, search, local network list, manual address and game code"> |

- **Host a game:** name (empty: "&lt;your character&gt;'s game"), minimum character level, maximum players (2 to 8), password and "Open to the Internet".
- **Join a game:** the games on your network appear by themselves with their difficulty, players, minimum level and a padlock if they have a password. Games from another version are greyed out. Below: manual address and game code.
- Names and passwords are typed with the on-screen keyboard (controller, touch or keyboard):

<p align="center"><img src="docs/images/launcher_osk_en.png" width="560" alt="On-screen keyboard"></p>

## Supported versions

| | Status | Requirements |
|---|---|---|
| **Linux ARM64** (ArmadaOS and other glibc distros) | Main target; tested on the AYN Odin 3 | Vulkan GPU (Mesa / Turnip), ~20 GB free to install (~9 GB once installed) |
| **Android ARM64** | Experimental; tested on the AYN Thor | Android 12 or newer, Vulkan 1.1, ~10 GB free. On Adreno GPUs you can optionally use your own Vulkan driver; Mali GPUs get Mesa PanVK bundled |
| **Game** | Required | Switch release **1.0.35** (`v2293760`, game 3.4.95035) + base game + **Reign of the Warlock** DLC |

- **1.0.34** only works with the previous Linux port release, which stays as it is and **is no longer maintained**. Everything new targets 1.0.35.
- For **multiplayer**, every player must run **the same VorteX Inferno version** (Linux and Android from the same release; the launcher shows yours). The host refuses the connection when the game version or the multiplayer protocol version differ.
- The original project's other systems (iOS, macOS, HarmonyOS) are **not supported** in this fork.

## Installing on Linux (Odin 3 with ArmadaOS)

The AppImage carries its own installer: you only need the AppImage and your files, no terminal.

1. From *Releases*, download `vortex-inferno-…-aarch64.AppImage`.
2. Put your files on the device (home folder or SD card): the base game (`.nsp`), the 1.0.35 update (`.nsp`), the Reign of the Warlock DLC (`.nsp`) and your `prod.keys`.
3. Open the AppImage (in desktop mode: make it executable in its properties or with `chmod +x`, then double-click). As the game is not prepared yet, the launcher shows **"Prepare the game"**: pick the files and where to install with the controller, and it does everything (extraction, pack, check), showing its progress.
4. It ends up installed at `~/Games/VorteX-Inferno/vortex-inferno.AppImage`, with an entry in the application menu (also usable to add it to Steam or to Game Mode).

**Coming from 1.0.34:** the installer finds your previous extraction and only asks for the 1.0.35 update.

**Updates:** the launcher tells you when a new version is out and updates itself from there. It does not ask for your files again: if the new version needs it, it rebuilds the game pack on its own in a few minutes (shown on screen).

More about the Linux port (how it works, building it yourself, known issues): [dm/linux/README.md](dm/linux/README.md).

## Installing on Android

The APK prepares the game by itself on the phone, like "Prepare the game" on Linux; no PC needed.

1. Copy to the phone your files dumped from your Switch: the base game (`.nsp`), the 1.0.35 update (`.nsp`, `v2293760`), the Reign of the Warlock DLC (`.nsp`) and your `prod.keys`.
2. Install `VorteX-Inferno-android.apk` (from *Releases*) and open it.
3. Tap **"Prepare the game"** and follow the steps: **1) your prod.keys** (first: without it the `.nsp` files cannot be recognised), 2) base game, 3) 1.0.35 update and 4) DLC. Each file is checked when picked; there is also a shortcut to pick all four at once.
4. Tap **"Prepare the game"**. It extracts the game from your `.nsp` files checking every file, adapts the program for Android, generates the interface and translates the shaders. It takes 10 to 30 minutes depending on the phone and keeps going if you leave the app. Meanwhile you can **turn the screens off** with a button (a touch or a controller button wakes them up); a sound tells you when it is done.
5. When it is done, go back to the launcher and tap **Play**.

- About **10 GB of free space** is needed. Before starting you choose **where to install it**: internal storage or SD card (the app's private folder, no special permissions) or another folder (asks for "all files" access). The pack (~0.7 GB) always goes on internal storage.
- **Free space:** when it finishes (and from the launcher) you can delete the `.nsp` files you used; the game no longer needs them, not even to update the app.
- **Uninstall the game:** button in the launcher. It deletes the prepared game and the extracted data; your saves are kept unless you tick the option.
- When you **update the app** you do not pick the `.nsp` files again: if needed, it only rebuilds the pack in a few minutes.
- If it stops (out of space, cancelled…), retrying continues where it stopped.
- **Advanced alternative:** you can still make the pack on Linux with `bash ~/vortex-inferno-build/src/dm/linux/tools/android_pack.sh` (or on a PC with `dm/tools/vortex_android.py`), copy the `VorteX Inferno` folder into `Download/` and use "play anyway" in the launcher.

### Graphics driver (Adreno and Mali GPUs, Android only)

In the **Game** tab, **"Graphics driver (Vulkan)"** chooses which Vulkan driver the game uses:

- **System:** the one your console or phone comes with. The recommended one on Adreno GPUs.
- **Bundled Mesa PanVK (Mali GPUs):** the app ships Mesa's open driver for Mali ([panvk-kbase-android](https://github.com/zenithblue-oss/panvk-kbase-android), version 26.3.1) and uses it by default until you pick another. It is experimental. If the game closes while starting twice in a row with it, the launcher goes back to the system driver by itself and tells you.
- **Your own driver:** "Add driver (.zip)" installs an AdrenoTools driver package (for example **Mesa Turnip**), the same `.zip` files emulators such as Eden use. They are kept inside the app and can be removed with "Remove". On Mali it lets you use a newer PanVK than the bundled one (the "adrenotools" package of each panvk-kbase-android release) without waiting for an app update.

If the game does not start or looks wrong with a driver, go back to "System". If the driver cannot be loaded, the game falls back to the system one by itself and notes it in the log. The option only appears on devices with an Adreno (Snapdragon) or Mali (MediaTek, Exynos, Tensor, Unisoc…) GPU. Linux does not need it: ArmadaOS uses Mesa directly.

### Problems and bug reports

- **"Share diagnostics (game log)"** sends the log (this run and the previous one) with whatever app you like. If the game crashed, do it before opening it again.
- **"Report a bug on GitHub"** saves the diagnostics to `Download/VorteX Inferno/diagnostico` and opens a prefilled issue: attach the file and submit it with your account.

## Multiplayer

<p align="center"><img src="docs/images/multiplayer_en.svg" width="900" alt="Multiplayer: host and guests over the local network, VPN or the Internet with a game code"></p>

- **Host:** in the **Multiplayer** tab, "Host a game". Your game listens on TCP port **4000** and announces itself on the local network (UDP 4001). From **2 to 8 players** counting you (4 by default; more than 4 may run slowly if your device is not powerful). Optional: name, minimum character level and password (it never travels over the network: it is checked with a challenge).
- **Join:** pick the game from the local network list (filter by difficulty, search by name) or type `IP:port`. It also works over **Tailscale or ZeroTier**, with no ports to open on the router.
- **Over the Internet, with no servers:** the host turns on **"Open to the Internet"**; the launcher opens the port on the router itself (PCP, NAT-PMP or UPnP) and shows a **game code** (`VX-…`) to send to your friend privately. The code carries your public IP: do not post it. It does not work behind CGNAT (common on mobile data); in that case use a VPN. Details: [docs/ONLINE.md](docs/ONLINE.md).
- Before starting, the launcher **checks with the host** (password, version, whether it is full…) and tells you why if you cannot get in.
- **Elysium and normal characters do not mix:** an Elysium game only accepts Elysium characters, and a normal game only normal ones (otherwise the launcher tells you why). Each player uses the shared stash of their own character type.
- The host saves each guest's character and sends it back to them, so what you get in their game stays on your character.
- On Android, while hosting, do not leave the app or turn the screen off: Android suspends it and the others get disconnected.

Protocol and technical details: [docs/MULTIJUGADOR.md](docs/MULTIJUGADOR.md).

## Building from source

- **Linux (AppImage):** `dm/linux/tools/build_appimage.sh` (see [dm/linux/README.md](dm/linux/README.md)). The all-in-one installer is made with `dm/linux/tools/make_installer.sh`.
- **Android (APK):** `gradle -p dm/android :app:assembleDebug` with SDK 36 and NDK 29 (see [dm/android/README.md](dm/android/README.md)). For the APK to prepare the game on the phone, add `-PdmPythonRuntime=<folder>` (Python 3.14 for Android and its packages, from `dm/android/python/build_runtime.sh`) and `-PdmShaderXlate=<folder>` (shader translator, from `dm/android/shaders/build_xlate.sh android`). Without Gradle: `dm/android/tools/manual_build/` (`native.sh` and `apk.sh`, with an external kit).

Some tools shared by Linux and Android (the overlay generator, the touch controls) still live in `dm/ios/`, a name inherited from the original project. The folder no longer contains any iOS app code.

## Credits

- **The original mobile port by [jhaizhou-ops](https://github.com/jhaizhou-ops)** and its contributors (MIT): the compatibility layer, the host, the controls, the game modes and almost everything that makes this project work. Among them, **@yyan160** (the Android port), **@biglawine** (the NVN→Vulkan engine) and **@vickwv**.
- **Rakanishu** by **N1v0k** (MIT): transmog with dyes, unsocketing, item comparison and the on-phone game builder for Android (reader of `.nsp` files, Python runtime and step runner).
- Third-party software bundled or used: Ryujinx (shader translator, MIT), deko3d (zlib), nvn.h (MIT), libdeflate (MIT), bcdec (MIT/Unlicense), FLIP (BSD-3), volk (MIT) and libadrenotools (BSD-2) for the Android graphics driver choice, Mesa PanVK from [panvk-kbase-android](https://github.com/zenithblue-oss/panvk-kbase-android) (MIT; downloaded when the APK is built, with its licence notice inside) as the bundled driver for Mali GPUs, font8x8 (public domain) for the Linux launcher, Capstone, Unicorn, hactool and the rest listed in [docs/DEPENDENCIES.md](docs/DEPENDENCIES.md).
- The icon is based on the original project's, with its text set in the Cinzel typeface (SIL Open Font License).
- Linux port, 1.0.35 migration, multiplayer, Android launcher and graphics driver choice: **RedVorteX-TV** ([YouTube channel](https://youtube.com/@redvortex-tv)).

## Legal

**You must own the game, including the Reign of the Warlock expansion.** VorteX Inferno is an independent, non-commercial project. It is not affiliated with, endorsed by or sponsored by Blizzard Entertainment or Nintendo. Diablo and Blizzard Entertainment are trademarks of Blizzard Entertainment, Inc.; Nintendo Switch is a trademark of Nintendo.

This repository, the AppImage and the APK contain no game files or keys and link to no download of them. Use it only with a copy you own and with keys dumped from your own console. The pack you generate contains game content: do not share it.

## License

MIT, like the original project. See [LICENSE](LICENSE).

**Reusing this code?** If you take code from VorteX Inferno (for example the multiplayer, the Internet mode or the launchers), the license requires you to keep its copyright notices, which include the link to the channel. We also ask you, as a favour, to credit VorteX Inferno in your README or credits with a link to [RedVorteX-TV](https://youtube.com/@redvortex-tv). Thank you!
