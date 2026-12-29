<p align="center"><img src="android/images/evenwake-icon.png" alt="A blue ocarina over a stone pedestal between two curtains of golden light" width="144"></p>

<h1 align="center">Evenwake</h1>

<p align="center">An Asterwake fork tuned for one game on one handheld:<br>
The Legend of Zelda: Ocarina of Time (Switch 2) on the AYN Thor. About 30 fps in Hyrule Field, and a steady 30 fps in Kokiri Forest, shown as 60.</p>

> [!IMPORTANT]
> **No game is included, and none will be.** You need your own copy of the game, dumped from your own console. Evenwake
> also contains no keys, firmware, saves or `Lossless.dll`. Don't ask for them here.
>
> Unofficial and experimental. Not affiliated with Nintendo, Lossless Scaling, AYN or the Asterwake project. Please don't
> report Evenwake's problems to Asterwake.

## What is different from Asterwake

- **Steady 30 fps** by default, and the game's own dynamic resolution aims at it.
- **About 30 fps in Hyrule Field.** 29.7 fps as an adult and 33.9 as a child, with the limit raised to 60 and frame generation off (25.4 as an adult with 1.4).
- **Shaders are made before you play.** The first start makes every shader known for the game, about 10 to 15 minutes on the Thor. Skipping it means short freezes while the rest is made. A shader nobody has met yet can still cause one.
- **Even frame generation.** Generated pictures are shown at even intervals, and no longer hold up the game. It costs
  about 17 ms of extra input delay.
- **Plants follow the load.** They are drawn nearer only when a view is too heavy.
- **Lighter defaults for the Adreno 740:** thinner grass, simpler shadows, fewer reflection updates, occlusion counts only where they pay.
- **RAM saver on by default,** so Android is less likely to close the game when you press Home. It still can if other apps need the memory: save first.
- **Bottom screen.** The Thor's lower screen shows a large map of where you are, for the fields, towns and dungeons, with your
  position, hearts, magic, rupees, the frame rate, the item on ZR and how many are left, Gold Skulltulas and Pieces of Heart.
  A dungeon has a button for each floor, and rooms you have not been in stay dark. **Quests** lists what is still open in the
  game's log, **Live** enlarges a part of the picture. Turned off, it shows the frame rate and other readings instead.
  **Apps** opens another app there, such as a video, while the game keeps running on top. Switch it on or off on the lower
  screen itself, in the in-game menu or in Settings. After using the other app, tap the game to give it the buttons back.
- **Its own look:** soft gold and orange, with a melody in place of the star.
- **Its own Turnip build** ([changes](android/tools/thor-turnip/evenwake/README.md)).

## Measured

16 GB AYN Thor, Snapdragon 8 Gen 2, game version 1.1.1, Kokiri Forest, frame generation 2x, December 24, 2026 (Evenwake 1.1):

| Place | Game fps | Shown fps | 1 % low |
|---|---|---|---|
| Beside Saria | 30.0 | 60.0 | 23.3 |
| Link's porch | 30.0 | 60.0 | 22.2 |
| Link's house | 30.0 | 60.0 | 24.4 |

The heaviest forest view found ran at 29.6. No other device has been tested.

The open world with the limit raised to 60 and frame generation off, December 28, 2026 (average game fps, 2 x 20 s, adult Link):

| Place | 1.4 | 1.5 |
|---|---|---|
| Hyrule Field | 25.4 | 29.7 |
| Kakariko Village | 31.0 | 32.1 |
| Zora's River | 32.1 | 33.7 |

As a child, 1.5 ran at 33.9 in Hyrule Field, 43.2 in Kokiri Forest and 34 to 42 in the Market. **The dungeons have not been measured.** Loading a
new area still pauses the picture for a moment, and on rare occasions the graphics driver stops for about a second and goes on; the cause is not known yet.

The bottom screen costs nothing measurable: at Lon Lon Ranch, with the limit at 60 and frame generation off, the game ran at 33.2 and
32.6 fps with the map and at 32.8 and 32.2 with it off (24 s each, in turn). It has no map where the game has none: Inside Ganon's
Castle, the Gerudo Training Ground, the bosses' own stages. It marks what the game's own map marks, and
no sooner: chests, locked doors and the boss with the compass, shops and games once met, hearts and tokens once taken; and dungeon entrances once visited. The picture is softer than on a Switch 2: 442 to 540 lines, scaled up. More in the
[game notes](dm/games/0400486024DEC000/README.md).

## Install

1. Install the APK from this project's releases. It sits beside Asterwake as a separate app, with its own saves.
2. Tap **Add game** and choose your own dump of the game (update 1.1.1).
3. Tap **Prepare** and let it finish. The first time takes a while.
4. Optional: frame generation needs `Lossless.dll` from your own copy of Lossless Scaling. Pick it in the settings.
5. Optional: to bring a save over, use **Saves › Back up saves** in Asterwake, then **Saves › Import save** in Evenwake.

From 1.5 on, Evenwake asks GitHub at start whether this project has a newer release, and shows its notes with **Update** and **Later**. Nothing is downloaded or installed unless you choose it. Version 1.4 and older do not check: install the newer APK over the old one, and don't uninstall first: uninstalling deletes the saves.

## Build

As Asterwake ([ASTERWAKE.md](ASTERWAKE.md)), with these properties:

```
./gradlew apk -PnxGames=0400486024DEC000 -PnxApp=evenwake -PnxLabel=Evenwake -PnxEvenwake=true \
  -PnxVersion=1.5 -PnxVersionCode=107 -PnxThorDriver=<turnip zip> -PnxPackStage=<stage>
```

## Licence and credits

The Android app is **GPL-3.0-or-later** as a whole; the full notices are in [android/NOTICE.md](android/NOTICE.md) and
[dm/third_party](dm/third_party/README.md), and the GPL text in [LICENSE](LICENSE). nxnative's own files keep their MIT
licence ([LICENSE-MIT](LICENSE-MIT)), and other
third-party code keeps its own. Each release's source is tagged with its version.

**Evenwake is a fork of [Asterwake](https://github.com/Link-248/asterwake)** (base: 1.3.4, commit d9d6cf75), changed in December 2026.
Almost everything here is the work of Asterwake's developers and the projects below. Also used: work by ZahakJ (Asterwake+)
and two driver patches from Ocarina Native. The grass and shadow settings follow an idea seen in Alpine; no code of it is used.

**Asterwake is built on** [nxnative](https://github.com/seedds/nxnative) by seedds (MIT), through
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
(the bundled Turnip is Asterwake's [recipe](android/tools/thor-turnip/universal/build-universal.sh) with [these changes](android/tools/thor-turnip/evenwake/README.md)).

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
