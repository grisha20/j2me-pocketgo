# j2me-pocketgo

English | [Русский](README.ru.md)

J2ME emulator that runs `.jar` / `.jad` games directly on Allwinner F1C100s handhelds with MiyooCFW (BittBoy PocketGo v1, BittBoy v3/v3.5, PowKiddy Q90/V90/Q20 mini). Put games into `/mnt/roms/JAVA/` and launch them from gmenu2x, no PC conversion needed.

The VM is based on [Nano-Java](https://github.com/mostazaniikkkk/Nano-Java) v2.0. On top of it there is a fixed-point JSR-184 (M3G) and Mascot Capsule v3 renderer, direct `/dev/fb0` output with tiled ROT90 for portrait games, OpenCORE AMR-NB, JSR-75 FileConnection, Nokia/Motorola/Samsung/Siemens APIs and a built-in launcher.

If you need maximum performance for a specific game, see [jar2pocketgo](https://github.com/grisha20/jar2pocketgo), which compiles a `.jar` into a native binary on PC.

## Tested games

Measured on PocketGo v1, MiyooCFW 2.0.0-beta.

| Game | API | FPS | RSS |
| :--- | :--- | :--- | :--- |
| Deep 3D | M3G | 46 | 6.0 MB |
| Rally Master Pro 3D | M3G | 19-22 | 7.5 MB |
| S.T.A.L.K.E.R. Mobile HD | M3G + AMR | 13 | 7.7 MB |
| Galaxy on Fire 2 | M3G | 82-87 (menu) | 7.6 MB |
| Devil May Cry 3D | Mascot Capsule v3, ROT90 | 24 (menu) | 5.4 MB |
| Aladdin 2 | MIDP 2.0 + AMR | 33 | 3.4 MB |
| Revival 2 | MIDP 2.0 | 22 | 3.4 MB |
| 2 Fast 2 Furious | MIDP 2.0, 208x208 | 21 | 4.8 MB |
| Gothic 3 | MIDP 2.0, ROT90 | 10 | 3.8 MB |

More details in [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md).

<table align="center">
  <tr>
    <td align="center"><img src="docs/screenshots/launcher_hw.png" width="260" alt="Launcher" /><br /><sub>Launcher</sub></td>
    <td align="center"><img src="docs/screenshots/deep3d_hw.png" width="260" alt="Deep 3D" /><br /><sub>Deep 3D</sub></td>
    <td align="center"><img src="docs/screenshots/stalker_hw.png" width="260" alt="S.T.A.L.K.E.R. Mobile HD" /><br /><sub>S.T.A.L.K.E.R. Mobile HD</sub></td>
  </tr>
  <tr>
    <td align="center"><img src="docs/screenshots/rally_master_pro.png" width="260" alt="Rally Master Pro 3D" /><br /><sub>Rally Master Pro 3D</sub></td>
    <td align="center"><img src="docs/screenshots/pause_menu.png" width="260" alt="Pause menu" /><br /><sub>Pause menu</sub></td>
    <td align="center"><img src="docs/screenshots/numpad.png" width="260" alt="Virtual numpad" /><br /><sub>Virtual numpad</sub></td>
  </tr>
</table>

## Installation

Download `j2me-pocketgo-miyoo-uclibc.zip` from [Releases](https://github.com/grisha20/j2me-pocketgo/releases) (use the `musl` zip only if your firmware is a shared-musl build). Extract it to the root of the SD card main partition, copy games into `/mnt/roms/JAVA/` (`/mnt/roms/J2ME/` also works if `/mnt/roms/JAVA/` is absent) and start J2ME PocketGo from the Emulators section.

If you copy files manually instead of unzipping directly on the device, restore the executable bit on the binary (manual copies can reset permissions to 644):

```bash
chmod +x /mnt/emus/j2me-pocketgo/j2me_pocketgo.elf
```

## Controls

| Where | Button | Action |
| :--- | :--- | :--- |
| Launcher | D-Pad, L1/R1 | Scroll, page |
| Launcher | A or START | Start game |
| Launcher | X / Y / SELECT | Favorite / filter / exit |
| Game | START + SELECT or RESET | Pause menu (scale, ROT90, key presets, remap, restart, exit) |
| Game | SELECT + B | Virtual 0-9 * # keypad |
| Game | SELECT + A / X / Y | Debug HUD / scale mode / mute |

Settings are saved per game in `.ini` files, RMS saves are kept per game next to the emulator.

## Building

Needs Python 3.8+ and JDK 8+. The host test runner is built with gcc/clang on Linux and macOS or Zig 0.13.0 on Windows. The handheld binary is built with Zig 0.13.0 and a MiyooCFW sysroot (uClibc or musl).

```bash
python3 build.py doctor          # show detected toolchains
python3 tools/sdk.py --zig       # optional, downloads Zig into .sdk/
python3 tools/sdk.py --miyoo     # optional, downloads MiyooCFW uClibc toolchain into .sdk/
python3 build.py test            # build classlib + host runner, run tests
python3 build.py release         # build ARM binary and SD card zip into release/
```

Toolchain paths can be overridden with `J2ME_JAVA_HOME` (or `JAVA_HOME`), `J2ME_ZIG`, `J2ME_MIYOO_TOOLCHAIN` and `J2ME_DYNAMIC_LINKER`.

CI runs the tests on Linux and Windows and builds the handheld binary against the `miyoocfw/toolchain-shared-uclibc` and `miyoocfw/toolchain-shared-musl` images. Pushing a `v*` tag publishes both SD card zips to Releases.

## Layout

```
build.py          build, tests, release packaging
tools/            SDK detection, icon generator, game smoke runner
src/vm/           Nano-Java VM
src/midp/         LCDUI, 2D graphics, RMS, JSR-75
src/m3g/          M3G and Mascot Capsule v3 renderer
src/audio/        mixer, MIDI synth, WAV, AMR-NB (third_party/opencore-amr)
src/ui/           launcher, pause menu, remapper, numpad, per-game config
src/platform/     miyoo (SDL 1.2 + /dev/fb0), host (headless test runner)
classlib/src/     CLDC 1.1, MIDP 2.0, Nokia, M3G, Mascot, vendor APIs, JSR-75
tests/            Java and MIDlet tests
docs/             architecture and compatibility notes
```

## License

Copyright (c) 2026 Grisha Goncharenko. PolyForm Noncommercial License 1.0.0, see [LICENSE](LICENSE).

Nano-Java is CC0 1.0 ([LICENSE.Nano-Java](LICENSE.Nano-Java)). OpenCORE AMR-NB is Apache License 2.0.
