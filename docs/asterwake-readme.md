> This is the README of [Asterwake](https://github.com/Link-248/asterwake), which Evenwake is built on, kept for its documentation. Its downloads are Asterwake's, not Evenwake's. Evenwake: [README](../README.md).

<p align="center"><img src="../android/images/asterwake-icon.png" alt="Asterwake's drone on a starfield" width="144"></p>

<h1 align="center">Asterwake</h1>

<p align="center">Switch 2 games, and a growing set of Switch 1 games, from your own dumps on Android.<br>
Built and tested on the AYN Thor.</p>

<p align="center"><b><a href="https://github.com/Link-248/asterwake/releases/tag/v1.3.4">Download Asterwake 1.3.4</a></b> ·
<a href="#install">Install</a> · <a href="../ASTERWAKE.md">Build</a> · <a href="https://github.com/Link-248/asterwake/releases">All releases</a></p>

<p align="center"><a href="https://ko-fi.com/dare_dev"><img src="https://ko-fi.com/img/githubbutton_sm.svg" alt="Tip the developer on Ko-fi"></a><br>
<sub>An optional personal tip to the developer. It buys nothing: no builds, features, early access or support, and Asterwake is the same for everyone.</sub></p>

> [!NOTE]
> Unofficial and experimental. Not affiliated with Nintendo. No game dumps, firmware, keys or complete translated
> shader libraries are included: use your own dump, made from your own console. [More](../docs/players/about.md).

## How it works

Asterwake emulates no hardware. A game's own ARM64 code runs on the phone's CPU, Asterwake supplies the system
services it calls, and its graphics are translated to Vulkan. Each game is prepared once into a **pack**: its code
rewritten for Android and its shaders translated for the phone's GPU. After that it plays like an app.

It is tuned for Snapdragon handhelds, with performance measured on a 16 GB AYN Thor (Snapdragon 8 Gen 2,
Adreno 740) with The Legend of Zelda: Ocarina of Time and Kirby Air Riders.

## What it does

**Playing**

- **Pipelines before play.** The game clock waits while the GPU compiles known pipelines. Ocarina of Time comes
  with 5,596 starter recipes. The app also remembers pipelines you discover. **Skip** lets you continue once active
  builds finish. **Predict unseen pipelines** tries extra combinations and is recommended for Ocarina on Adreno 740
  with Turnip.
- **Shaders while playing.** Games with a bundled profile and a writable shader cache can start before translation
  finishes when this option is enabled. Games with generated profiles need a shader library first.
- **Background pipelines** (on by default). A pipeline a game needs and the cache lacks is built on background
  threads, so a first sight gives a brief pop-in instead of a freeze; a pass into a texture the game keeps still waits.
  Turn it off for a game to wait for every pipeline.
- **GPU drivers.** [Universal v3](../docs/guides/gpu-drivers.md) is the default on supported Adreno 6xx, 7xx and 8xx
  devices. A driver you choose for one game takes priority. Ocarina of Time recommends Universal v3 and Kirby Air
  Riders uses R3 for lighting when available. Games without a specific choice or recommendation follow Settings.
- **Ocarina of Time.** Once the app verifies an Adreno 740 with Universal v3, it recommends **Skip query waits**
  on and **Skip occlusion counts** off. This keeps real visibility results. Other games keep their query defaults.
- **The second screen.** **Lower screen** shows live stats (game and presented frame rate, frame and GPU time, a
  60-second frame-time graph, temperatures, battery and driver), the game's cover, its companion, or nothing. Hold
  the stats or cover page to open another app there. Close that app to return.
- **Frame rate.** Caps of 20 to 60 fps, and 90 or 120 on screens that have them, for games that pick their own rate.
  A cap is a ceiling, and a game whose rate the host limits but does not pace can also run **Uncapped**.
  **Frame clock** keeps Super Mario Bros. Wonder 1.2.1 and The Hundred Line 1.2.1 at the right speed at any rate.

**Your games**

- **Add game** opens the file picker. Choose a NUP, NSP, XCI, NSZ or XCZ file, or a file inside your dump folder.
  For a supported update, the app uses the original game or asks for it and writes a separate NUP.
- **Encrypted imports** require your own console’s `prod.keys`. Supply `title.keys` if prompted
  ([details](../ASTERWAKE.md#import-an-encrypted-switch-nsp)).
- **Switch 2 Editions** (experimental). A compatible dump folder or paired NUP appears as one game. Choose an
  edition on first play or change it later on the game page. The editions share saves and have separate packs.
  See [preparing the second edition](../docs/guides/pc-mac-packing.md) for when you need a computer.
- **Prepare** can queue games, pause and resume. On Android 15 or later, tap **Resume** if Android interrupts a
  long job. **Shader workers** sets an upper limit. Heat or memory pressure can reduce the number of workers.
- **Storage.** For eligible app copies, conversion replaces the NUP with a verified NX. **Convert back to NUP**
  restores the game files. For an external NUP, wait for **Keep only NX** to finish before moving the original.
  Keep a separate backup before uninstalling. [Storage guide](../docs/guides/storage-access.md)
- **Mods** for every game: data mods (text, textures, translations) apply at the next start; code mods (`exefs/` or
  IPS patches) apply after **Build with mods**. **Cheats** import as Atmosphère `.txt` files.
- **Miis**: create and edit them, or import another emulator's Mii database. User pictures can be cropped.
- **Companions** (experimental): per-game second-screen packages, 28 bundled for Switch 1 titles. A package with a
  load plan patches the game to read live data, as Pokémon Legends: Z-A 2.0.2's lower screen does.

The experimental [ARM64 Linux build](../linux/README.md#second-screen) can show a compatible, manually installed companion
on the Thor’s lower screen when the compositor leases that panel to the game.

## Games

### On the Thor

Results on the AYN Thor with the bundled Turnip, from Asterwake 1.0.0 to 1.0.5. The Switch 1 results are short play
tests, not full playthroughs.

| Game | Profile | Status on the Thor |
|---|---|---|
| The Legend of Zelda: Ocarina of Time (`0400486024DEC000`) | Bundled | Plays with full foliage; about 22–23 fps on the Castle Town walk; intermittent white flashes and road texture corruption remain under investigation ([notes](../dm/games/0400486024DEC000/README.md)) |
| Kirby Air Riders (`040077201BE50000`) | Bundled, experimental | Boot, menus and a race at 30 fps. Daylight lighting needs a retest on 1.3.0 ([notes](../dm/games/040077201BE50000/README.md)) |
| Pokémon Legends: Z-A (`0100F43008C44000`) | Switch 1, bundled | 2.0.2 holds a 30 fps cap; its lower-screen companion shows live data ([notes](../dm/games/0100F43008C44000/README.md)) |
| DRAGON BALL: Sparking! ZERO (`010035F022078000`) | Switch 1, generated | Prepares on the phone; menus at 30 fps, battles 55–60 with characters, lighting and ground drawn |
| STAR WARS: The Force Unleashed (`0100153014544000`) | Switch 1, generated | Opening crawl and about six minutes of Kashyyyk at 60 fps |
| Metroid Dread (`010093801237C000`) | Switch 1, generated | Early gameplay at 60 fps |
| Metroid Prime 4: Beyond - Nintendo Switch 2 Edition (`010019A01E2F2000`) | Switch 2 Edition, generated | About 60 fps over a 17-minute session; the Facility's window and wall fixes are in 1.0.3 and 1.0.4 |

Other games may start with a generated profile, untested.

### More Switch 2 games with a bundled profile

Results reported on other Android phones (a Snapdragon 8 Elite Gen 5, an AYN Odin 3), not yet repeated on the Thor.
The full list is the [games table](../dm/games/README.md#games).

| Game | Version | Status | Notes |
|---|---|---|---|
| Donkey Kong Bananza (`040074A01BF12000`) | update 458752 | Supported | 30 fps |
| Fire Emblem Fortune's Weave (`04007EF01F8AE000`) | update 131072 | Supported | 30 fps; native 4:3 option; on Adreno 740 pick Turnip |
| Mario Kart World (`0400C3F00006E000`) | 1.8.0 | Supported | a phone cooler is recommended; a 16 GB device |
| Pokémon Pokopia (`0400A3A01EE4C000`) | update 655360 (Ver. 2.0.1) | Supported | about 60 fps |
| The Legend of Zelda: Ocarina of Time (`0400486024DEC000`) | 2.0 | Experimental | plays on the system driver and Turnip, full foliage; about 30 fps in Kokiri Forest, 50 indoors |
| Star Fox (`0400E88025B1A000`) | update 131072 | Supported | played from start to finish by a player, who reported no problems; frame rate and memory not measured |
| Mario Tennis Fever (`0400D4201C6EA000`) | update 327680 (1.1.1) | Experimental | plays at 60 fps on Turnip on the tested phone; Qualcomm's own driver stalls and shows dark patches on the player intros; a long first Prepare (35,045 shaders) |
| Fast Fusion (`040041E0212AE000`) | update 262144 | Experimental | in bring-up: title, menus and races at about 60 fps on the system driver and Turnip on the tested phone; the game's own GRAPHICS modes have no effect yet |
| Hyrule Warriors: Age of Imprisonment (`04003F40232DE000`) | update 196608 | Experimental | in bring-up: menus, opening movie, cutscenes and the first field at 52-56 fps on Turnip on the tested 16 GB handheld; battles and the system driver are not tested yet |
| Super Mario Bros. Wonder - Nintendo Switch 2 Edition (`040015100B514001`) | update 327680 (1.2.1), program 1 | Experimental | reached a first course at 30 fps on Turnip on one phone; the system driver is not tested; needs a dump with the edition's own program |
| Splatoon Raiders (`0400380020056000`) | update 65536 | Experimental | boots and runs, but not playable yet (very low frame rate) |

The app tells you if your dump is another version. Games with a recommendation for your phone show it at the top of
their ⋯ page. Game language follows the phone or can be set per game.
[Experimental games](../docs/guides/experimental-games.md) has their known problems and how to help.

## Measured on the Thor

Single changes, each measured on the Thor against the same build without it, with Turnip. They are not a stock
versus Asterwake benchmark, and the gains should not be added together.

| Change | Without | With | Where |
|---|---:|---:|---|
| Ocarina shader edits | 7.7 fps | 19.4 fps | Castle Town market, 12 s per state |
| Vertex-shader rewrite | 49.3 ms GPU | 39.6 ms GPU | the same market spawn |
| GPU occlusion culling | 19.4–19.5 fps | 21.8–22.2 fps | Castle Town |
| Reuse freed textures | 17.8–19.0 fps | 20.0–20.2 fps | Hyrule Field |
| Favor game threads | worst frame 110–121 ms | worst frame 82–89 ms | Castle Town |
| Bundled Ocarina pipelines | 3,456 | 5,596 | coverage, not a frame rate |

These measurements cover individual changes in earlier builds. Check **Recommended** on the game page for
the settings that apply to your GPU and driver today.

## Install

**You need** an Android 13+ phone or handheld (64-bit ARM, Vulkan 1.3; a Snapdragon (Adreno) GPU for custom drivers
such as the bundled Turnip) and your own dump of the game. We recommend at least 12 GB of RAM for most games and
16 GB for Mario Kart World. A Windows PC or a Mac and a cooler help.

**Ocarina of Time** starts with **RAM saver** set to **On** on 12 GB devices and **Strong** on 8 GB devices.
Strong lowers texture detail and keeps the game's normal viewing distance. Support for 8 GB is experimental.
We tested both memory limits by reserving RAM on a 16 GB Thor. Results on other devices may vary.

1. Install the [Asterwake APK](https://github.com/Link-248/asterwake/releases/tag/v1.3.4).
2. Tap **Add game** and pick your game's file, or any file inside a dump folder to add that folder. For a folder the
   app needs All files access: it asks, or offers to copy the folder.
3. Tap **Prepare**. Keep the phone charging while the app works in the background. Tap **Play** when ready.

**On a PC or a Mac** ([guide](../docs/guides/pc-mac-packing.md)), much faster and recommended for Mario Kart World:
download this repository and double-click `scripts\bananative.bat` (Windows) or `scripts/bananative.command` (Mac).
Pick the game, click **Prepare**, then copy the game folder to the phone with the pack next to it
(`<title ID>-work/android-pack`) and add the game. Mac is tested; Windows is not yet tested on a real PC.
You can also import a decrypted `.nx` archive on a computer. [NXFormat import guide](../docs/guides/pc-mac-packing.md#import-an-nxformat-archive)

**Updating.** Let preparation finish first. Install `asterwake-1.3.4.apk` over the existing app
(`dev.asterwake.android`) to keep your saves, settings and packs. The built-in updater checks
[Asterwake releases](https://github.com/Link-248/asterwake/releases) and verifies the APK’s SHA-256.
Stable, Hotfix and Preview offer 1.3.4. You can also install the APK from the release page.
[Asterwake NPU 3](https://github.com/Link-248/asterwake/releases/tag/npu-3) is a
separate, optional package and has not changed.

## Problems

- Settings › Help › **Readiness check** says what your phone is missing, with shortcuts to the driver, file access and
  app settings.
- For a log worth sending, turn on Settings › **Debug logs**, play until the problem happens, then use the game's ⋯
  button › **Storage** › **Share log**.
- Report problems in an [issue](https://github.com/Link-248/asterwake/issues/new/choose) with the app version, device,
  driver and log. More: [Troubleshooting](../docs/guides/troubleshooting.md).

> [!IMPORTANT]
> Download Asterwake only from its [release page](https://github.com/Link-248/asterwake/releases). Nobody from the
> project will ask you for money, keys or game files.

## Guides

[Getting started](../docs/guides/getting-started.md) ·
[PC or Mac](../docs/guides/pc-mac-packing.md) ·
[Storage access](../docs/guides/storage-access.md) ·
[Saves](../docs/guides/saves.md) ·
[Packs and app updates](../docs/guides/packs-and-updates.md) ·
[GPU drivers](../docs/guides/gpu-drivers.md) ·
[Troubleshooting](../docs/guides/troubleshooting.md) ·
[Experimental games](../docs/guides/experimental-games.md) ·
[Mods](../wiki/Mods.md)

## Releases

- **[1.3.4](https://github.com/Link-248/asterwake/releases/tag/v1.3.4)** improves RAM Saver Strong and shader preparation,
  adds per-game GPU diagnostics and supports importing RomFS-only mods.
- **[1.3.1](https://github.com/Link-248/asterwake/releases/tag/v1.3.1)** attempts to fix the “2 base packages”
  error when importing a paired NUP. If you saw this error on 1.3.0, try the same file again.
- **[1.3.0](https://github.com/Link-248/asterwake/releases/tag/v1.3.0)** ships Universal v3, fixes a hang with
  **Skip query waits** and corrects texture and mesh rendering. It adds NX storage controls, experimental paired
  NUPs, resumable preparation after Android timeouts and second-screen support on ARM64 Linux.
- **[1.2.0](https://github.com/Link-248/asterwake/releases/tag/v1.2.0)** adds the lower-screen dashboard,
  paired controller rumble and support for the optional NPU 3 package.
- **[1.1.1](https://github.com/Link-248/asterwake/releases/tag/v1.1.1)** updated Ocarina’s frame rate and
  RAM saver recommendations on Adreno 740 and marked the bundled default in the driver picker.
- **[1.1.0](https://github.com/Link-248/asterwake/releases/tag/v1.1.0)** improves Ocarina of Time on 12 GB devices, adds experimental 8 GB support,
  fixes streaks in Hyrule Field and reduces storage writes on 16 GB devices. It also adds the Turnip c5ef4bd driver, five languages
  and the option to open apps on the Thor's lower screen.
- **[1.0.13](https://github.com/Link-248/asterwake/releases/tag/v1.0.13)**: lower memory in Ocarina of Time with no climb over
  long sessions, a Texture detail setting, RAM saver as one switch, and setting sliders that keep your pick.
- **[1.0.12](https://github.com/Link-248/asterwake/releases/tag/v1.0.12)**: large textures kept out of RAM in every game, more shaders
  compiling on Qualcomm's driver on the Thor, a sparse-texture Turnip build to test, and the bundled Turnip builds on every
  Adreno phone.
- **[1.0.11](https://github.com/Link-248/asterwake/releases/tag/v1.0.11)**: Ocarina of Time's floors no longer turn plaid after moving
  between rooms of a dungeon.
- **[1.0.10](https://github.com/Link-248/asterwake/releases/tag/v1.0.10)**: Ocarina of Time's Kokiri Forest floor no longer turns plaid
  after a long session.
- **[1.0.9](https://github.com/Link-248/asterwake/releases/tag/v1.0.9)**: shorter hitches when Ocarina of Time loads an area,
  a volume setting, playing beside other apps' sound, and audio fixes.
- **[1.0.8](https://github.com/Link-248/asterwake/releases/tag/v1.0.8)**: Ocarina of Time gives back memory it was wasting: half the long
  hitches, and it holds up better in the background.
- **[1.0.7](https://github.com/Link-248/asterwake/releases/tag/v1.0.7)**: Metroid Prime 4 without its stalls and its timer crash, and
  Ocarina of Time's Zora's Domain without the blinking vegetation, white flashes, menu hitch and pillar garbage.
- **[1.0.6](https://github.com/Link-248/asterwake/releases/tag/v1.0.6)**: card styles for the Home screen (Square, Portrait or Wide, in every
  layout) and a fix for the crash when opening Settings › Display › Companion.
- **[1.0.5](https://github.com/Link-248/asterwake/releases/tag/v1.0.5)**: companions that patch the game (Pokémon Legends: Z-A 2.0.2's lower
  screen, with live data), frame rate caps that reach the set rate in every game, background pipelines on by default, tessellated
  draws back, and the Thor keyboard kept after a game ends.
- **[1.0.4](https://github.com/Link-248/asterwake/releases/tag/v1.0.4)**: a hotfix that corrects vertex input arrays in shader libraries
  translated before 1.0.3, in every game, without preparing them again.
- **[1.0.3](https://github.com/Link-248/asterwake/releases/tag/v1.0.3)**: Ocarina of Time on the Thor skips occlusion counts (a Hyrule Field route
  from 20.3–21.3 to 22.2 fps) and shares pipelines across drivers, Metroid Prime 4's Facility fixes, three more bundled Turnip builds,
  a Z-A 2.0.2 timing plan, Console mode and Custom resolution.
- **[1.0.2](https://github.com/Link-248/asterwake/releases/tag/v1.0.2)**: Emulated mesh shaders spill far less on the Adreno 740
  (mesh work 10.9 % cheaper, a Hyrule Field walk from 18.0 to 19.0 fps in Ocarina of Time) and the test builds named Asterwake.
- **[1.0.1](https://github.com/Link-248/asterwake/releases/tag/v1.0.1)**: Faster plant shaders for Ocarina of Time
  (GPU 67.8 to 56.5 ms at the Zora's Domain cave entrance with Full vegetation), the drone launcher icon and the Linux
  AppImage renamed to Asterwake.
- **[1.0.0](https://github.com/Link-248/asterwake/releases/tag/v1.0.0)**: the first full release. A new look,
  pipelines built before play, the stats screen, NSP/XCI/NSZ/XCZ import with updates, code mods, Miis, companions and
  the Thor's own Turnip build.
- **[Preview 9](https://github.com/Link-248/asterwake/releases/tag/v0.3.51-aw131)** (0.3.51-aw131): Switch 1 games,
  Kirby Air Riders fixes, faster Prepare on the phone, encrypted NSP import, shaders while playing and frame rate caps.
- **[Preview 8](https://github.com/Link-248/asterwake/releases/tag/v0.3.51-aw82)** and
  **[Preview 7](https://github.com/Link-248/asterwake/releases/tag/v0.3.51-aw52)**: Kirby menu lighting, Prepare before
  play, the Ocarina vertex-shader work and Thor integration. Earlier previews are on the
  [release page](https://github.com/Link-248/asterwake/releases).

## Contributing

Each game's note says what is known and what is open ([games table](../dm/games/README.md#games)). Working on the code:
[docs/agents](../docs/agents/README.md), [android/README.md](../android/README.md), and [ASTERWAKE.md](../ASTERWAKE.md) for
building and maintaining Asterwake. Report problems and send pull requests on
[Asterwake's issues](https://github.com/Link-248/asterwake/issues).

## Licence and credits

The Android app is **GPL-3.0-or-later** as a whole; the full notices are in [android/NOTICE.md](../android/NOTICE.md) and
[dm/third_party](../dm/third_party/README.md), and the GPL text in [LICENSE](../LICENSE). nxnative's own files keep their MIT
licence ([LICENSE-MIT](../LICENSE-MIT)), and other
third-party code keeps its own. Each release's source is tagged with its version.

**Built on** [nxnative](https://github.com/seedds/nxnative) by seedds (MIT), through
[Banana Native](https://git.eden-emu.dev/moceure/BananaNative) and its contributors (listed below).

**Code from:** [Peanuts Native](https://github.com/igawa6/peanuts-native) and [Eden Duo](https://github.com/igawa6/eden-duo)
by igawa6 (with the [companion packages](https://github.com/igawa6/eden-duo-companions)),
[Ryujinx](https://github.com/Ryujinx/Ryujinx), [d2r-mobile](https://github.com/jhaizhou-ops/d2r-mobile),
[lsfg-vk](https://lsfg-vk.dev), [Eglantine](https://github.com/djihads80/eglantine),
[switch2mac](https://github.com/azmasm/switch2mac), [Hokkaido](https://github.com/pavelgajdo/Hokkaido),
[Anka Native](https://github.com/EddizEge/AnkaNative), [Swap2-Native](https://github.com/mamcjr/Swap2-Native),
[MacNativeGames](https://github.com/ly05010419/MacNativeGames), [plumber-racer-2](https://github.com/cheemu21/plumber-racer-2),
[nx2android](https://github.com/shirai91/nx2android), [deko3d](https://github.com/devkitPro/deko3d),
[AstralChain-Dynamic-FPS](https://github.com/yogesh1239/AstralChain-Dynamic-FPS), SciresM and Kaphotics (DRPF),
[mkw-recomp](https://github.com/adriadam10/mkw-recomp), Hookshot by NotRexed,
[dkb-pc-recomp](https://github.com/Lucas-blip-png/dkb-pc-recomp), [Recompia](https://github.com/Dittobyte/Recompia),
Qualcomm's [Snapdragon GSR](https://github.com/SnapdragonStudios/snapdragon-gsr), AMD's
[FidelityFX](https://github.com/GPUOpen-LibrariesAndSDKs/FidelityFX-SDK) and [Mesa](https://gitlab.freedesktop.org/mesa/mesa)
(the bundled Turnip is Asterwake's own [build](../android/tools/thor-turnip/universal/build-universal.sh)).

**Bundled libraries:** CPython, Capstone, LZ4, Zstandard, SPIRV-Tools, the .NET runtime, libvpx, dav1d, stb, JSON for
Modern C++, unordered_dense, BC and ASTC decoders, Noto Sans, the Vulkan headers and the
[Bitcount](https://github.com/petrvanblokland/TYPETR-Bitcount) font.

**Findings and formats from:** [kartnative](https://github.com/pahorema/kartnative),
[NX2navi-Trainer](https://github.com/Miragui/NX2navi-Trainer), [Atmosphère](https://github.com/Atmosphere-NX/Atmosphere),
[zbic](https://github.com/kinnay/zbic), [nup](https://github.com/a55uka/nup), [NSP Box](https://github.com/smarkyie/NSP-Box),
[ard-tools](https://github.com/roccodev/ard-tools), [xc3_lib](https://github.com/ScanMountGoat/xc3_lib) and
[FPSLocker Warehouse](https://github.com/masagrator/FPSLocker-Warehouse).

Thanks to all of them, and to everyone who reported issues or sent pull requests.

<details>
<summary>Upstream contributors</summary>

<!-- contributors:start -->
[1982tito](https://git.eden-emu.dev/1982tito), [aidankinzett](https://git.eden-emu.dev/aidankinzett), [Amost-](https://github.com/Amost-), [blasteryui](https://git.eden-emu.dev/blasteryui), [casual-goon](https://git.eden-emu.dev/casual-goon), [Cer0-D](https://github.com/Cer0-D), [cr1stian](https://git.eden-emu.dev/cr1stian), [dopper](https://git.eden-emu.dev/dopper), [drew2388](https://git.eden-emu.dev/drew2388), [endSly](https://git.eden-emu.dev/endSly), [FrenklinFish](https://git.eden-emu.dev/FrenklinFish), [huahuahuahuahuahuahuahua](https://github.com/huahuahuahuahuahuahuahua), [iH8Ecchi](https://git.eden-emu.dev/iH8Ecchi), [inazuma2k8](https://git.eden-emu.dev/inazuma2k8), [ishtiaq156](https://github.com/ishtiaq156), [ligne12](https://github.com/ligne12), [loganrennick](https://git.eden-emu.dev/loganrennick), [lsmsmx](https://github.com/lsmsmx), [miol7s.h](https://git.eden-emu.dev/miol7s.h), [mleo2003](https://github.com/mleo2003), [MOHAMM3DX](https://git.eden-emu.dev/MOHAMM3DX), [nebadasSwifty](https://git.eden-emu.dev/nebadasSwifty), [nevercholt](https://git.eden-emu.dev/nevercholt), [Omnicrash](https://git.eden-emu.dev/Omnicrash), [P1R4N351](https://git.eden-emu.dev/P1R4N351), [parsifal295](https://github.com/parsifal295), [pyrodonkey](https://git.eden-emu.dev/pyrodonkey), [racerx](https://git.eden-emu.dev/racerx), [Raphix91](https://github.com/Raphix91), [sabogalc](https://git.eden-emu.dev/sabogalc), [ts-miller](https://git.eden-emu.dev/ts-miller), [v0lumehi](https://github.com/v0lumehi), [vscunha](https://git.eden-emu.dev/vscunha), [Wick3dPhant0m](https://git.eden-emu.dev/Wick3dPhant0m), [wraphs](https://git.eden-emu.dev/wraphs)
<!-- contributors:end -->

</details>

Only use games you own. Don't ask for games, keys or dumps.
