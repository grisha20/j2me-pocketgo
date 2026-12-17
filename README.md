# j2me-pocketgo

**English** | [Русский](README.ru.md)

Standalone J2ME (`.jar` / `.jad`) emulator for **Allwinner F1C100s** handhelds running **MiyooCFW 2.0.0-beta** (32 MB RAM, 320×240 RGB565, ARM926EJ-S, no FPU, no GPU). Copy `.jar`/`.jad` files onto the SD card (`/mnt/roms/J2ME/`) and run them directly on the console — including **JSR-184 (M3G)** and **Mascot Capsule v3** 3D games — without PC AOT conversion.

> Need maximum CPU-bound FPS via ahead-of-time Java→C99 compilation on PC? See the companion project **[jar2pocketgo](https://github.com/grisha20/jar2pocketgo)**.

## Supported Hardware

Any handheld on the **Allwinner F1C100s / ARM926EJ-S** platform running **MiyooCFW 2.0.0-beta** (or MiyooCFW 1.3.3+ / uClibc or shared-musl + SDL 1.2):
- **BittBoy PocketGo v1** (tested on real hardware, MiyooCFW 2.0.0-beta)
- **BittBoy v3 / v3.5**
- **PowKiddy Q90 / V90 / Q20 mini**

## How It Works

```
  /mnt/roms/J2ME/*.jar|.jad  +  classlib.jar (CLDC 1.1 / MIDP 2.0 / M3G / Mascot / JSR-75)
                │
                ▼
  Nano-Java v2.0 JVM (direct threaded dispatch, mark-and-sweep GC, green threads)
        ├──► 2D (gfx.c)          ──► native RGB565, 0 float/double
        ├──► 3D (m3g_bridge.c)   ──► zero-copy ARRAY_DATA -> fixed-point C++ M3G / Mascot v3
        ├──► Audio (mixer.c)     ──► 22050 Hz integer mixer (MIDI synth + WAV + OpenCORE AMR-NB)
        └──► Display (present.c) ──► direct mmap(/dev/fb0) (1:1 or 8×8 tiled ROT90 CCW + PLD)
```

### Technical Details
- **Footprint:** `j2me_pocketgo.elf` is **322 KB** (zero `libstdc++`), full release archive is **~406 KB**. Real RSS on PocketGo v1: **2.25 MB** in launcher, **3.4–4.8 MB** in 2D games, **5.4–7.7 MB** in 3D games (leaving ~15–19 MB free on 32 MB RAM).
- **ARM926EJ-S optimization:** compiled with `-mcpu=arm926ej_s -marm -mfloat-abi=soft -O3` (no `-flto`). Computed-goto threaded dispatch in `interp.c` (+29–39% over switch loop) and integer fixed-point `gfx_arc` (25.2× over soft-float `atan2`).
- **Fixed-point 3D without FPU:** zero-copy array bridge from `Nano-Java`'s non-moving heap directly into the C++ **JSR-184 (M3G)** and **Mascot Capsule v3** rasterizer/skinning pipeline.
- **Display & VT safety:** direct `mmap(/dev/fb0)` (`1.7 ms/f` 1:1, fallback via `J2ME_NO_DIRECT_FB=1`), 8×8 cache-tiled `ROT90 CCW` with `PLD` and auto-rotated D-Pad, RAM-staged flicker-free HUD/menus, `miyoo_reset_vt()` before `SDL_Init`.
- **APIs:** CLDC 1.1, MIDP 2.0 (`Canvas`, `GameCanvas`, `Sprite`, `TiledLayer`, `LayerManager`, `Form`/`List`, PNG, persistent per-game RMS), Nokia UI, Motorola/Samsung/Siemens vendor shims, JSR-82 Bluetooth stubs, sandboxed **JSR-75 (`FileConnection`)** under `<data>/fs/`.

---

## Tested Games (PocketGo v1 @ 696 MHz)

| Game | API / Mode | PocketGo v1 | `present` | `VmRSS` | Notes |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Deep 3D** | JSR-184 M3G (`320×240`) | **46.7 FPS** | 1.9 ms | 6.0 MB | Live 3D underwater base |
| **Rally Master Pro 3D** | JSR-184 M3G (`320×240`) | **19.3–22.1 FPS** | 1.8 ms | 7.5 MB | 3D track flyby; 50 FPS menu, Career verified |
| **S.T.A.L.K.E.R. Mobile HD** | JSR-184 M3G + AMR (`320×240`) | **13.6 FPS** | 2.3 ms | 7.7 MB | 3.8 MB JAR, live 3D level |
| **Galaxy on Fire 2** | JSR-184 M3G (`320×240`) | **82–87 FPS** *(menu)* | 1.7 ms | 7.6 MB | Clean start & menu |
| **Devil May Cry 3D** | Mascot Capsule v3 (`ROT90`) | **24.7 FPS** *(menu)* | 4.1 ms | 5.4 MB | Portrait 8×8 `ROT90 CCW` |
| **Aladdin 2** | MIDP 2.0 + AMR (`320×240`) | **33.3 FPS** | 1.7 ms | 3.4 MB | Game frame cap |
| **Revival 2** | MIDP 2.0 (`320×240`) | **22.5 FPS** | 1.7 ms | 3.4 MB | 4X strategy |
| **2 Fast 2 Furious** | MIDP 2.0 (`176×208 fit`) | **21.4 FPS** | 3.0 ms | 4.8 MB | Auto-quirk `176×208` |
| **Gothic 3** | MIDP 2.0 (`240×320 ROT90`) | **10.2 FPS** | 4.8 ms | 3.8 MB | Intro cap |

> Measured on real **BittBoy PocketGo v1** (`MiyooCFW 2.0.0-beta`, `696 MHz`, direct `/dev/fb0`). Automated regression suite passes **8/8** on Linux & Windows CI. Full benchmarks: [docs/COMPATIBILITY.md](docs/COMPATIBILITY.md).

### Screenshots

<table align="center">
  <tr>
    <td align="center" width="33%">
      <img src="docs/screenshots/launcher_hw.png" width="260" alt="Built-in Launcher" /><br />
      <b>Built-in Launcher</b><br />
      <sub>PocketGo v1 `/dev/fb0` · 2.25 MB RSS</sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/screenshots/deep3d_hw.png" width="260" alt="Deep 3D" /><br />
      <b>Deep 3D</b><br />
      <sub>JSR-184 M3G · 46.7 FPS · 6.0 MB RSS</sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/screenshots/stalker_hw.png" width="260" alt="S.T.A.L.K.E.R. Mobile HD" /><br />
      <b>S.T.A.L.K.E.R. Mobile HD</b><br />
      <sub>JSR-184 M3G + AMR · 13.6 FPS · 7.7 MB RSS</sub>
    </td>
  </tr>
  <tr>
    <td align="center" width="33%">
      <img src="docs/screenshots/rally_master_pro.png" width="260" alt="Rally Master Pro 3D" /><br />
      <b>Rally Master Pro 3D</b><br />
      <sub>JSR-184 M3G · 19.3–22.1 FPS · 7.5 MB RSS</sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/screenshots/pause_menu.png" width="260" alt="Pause Menu" /><br />
      <b>Pause Menu</b><br />
      <sub>Scale / ROT90 / Presets / Remap / `.ini`</sub>
    </td>
    <td align="center" width="33%">
      <img src="docs/screenshots/numpad.png" width="260" alt="Virtual Numpad" /><br />
      <b>Virtual Numpad</b><br />
      <sub>`SELECT + B` · Hold `A` / Tap `X`</sub>
    </td>
  </tr>
</table>

---

## Installation (MiyooCFW)

1. Download `j2me-pocketgo-miyoo-uclibc.zip` (for MiyooCFW 2.0.0-beta / 1.3.3; or `-musl.zip` for shared-musl builds) from **GitHub Releases**.
2. Extract to the root of the SD card main partition (`/mnt/`):
   - `emus/j2me-pocketgo/` (`j2me_pocketgo.elf`, `classlib.jar`, `j2me-pocketgo.png`)
   - `gmenu2x/sections/emulators/j2me-pocketgo`
   - `roms/J2ME/`
3. Copy `.jar` / `.jad` games into `/mnt/roms/J2ME/`.
4. Launch **J2ME PocketGo** from `gmenu2x` → **Emulators**.

### Controls & Hotkeys

| Context / Combo | Action |
| :--- | :--- |
| **Launcher:** `D-Pad` / `L1` `R1` | Scroll / page jump |
| **Launcher:** `A` or `START` | Launch game |
| **Launcher:** `X` / `Y` / `SELECT` | Toggle favorite / cycle filter / exit to `gmenu2x` |
| **In-Game:** `START + SELECT` or `RESET` | Pause Menu (screen size, scale/`ROT90`, preset, remap, save `.ini`, restart, exit) |
| **In-Game:** `SELECT + B` | Virtual `0–9 * #` Numpad (`A` hold, `X` quick tap) |
| **In-Game:** `SELECT + A` / `X` / `Y` | Toggle Debug HUD / cycle scale mode / toggle mute |

---

## Building & Testing from Source

Requires **Python 3.8+** and **JDK 8+** (`javac`/`jar`). Host builds use native `gcc`/`clang` on Linux/macOS or Zig `0.13.0` on Windows; Miyoo ARM builds use **Zig 0.13.0** + MiyooCFW sysroot (`uClibc` or `musl`).

```bash
# 1. Check detected toolchains
python3 build.py doctor

# 2. (Optional) Download Zig 0.13.0 and/or MiyooCFW uClibc toolchain into .sdk/
python3 tools/sdk.py --zig
python3 tools/sdk.py --miyoo

# 3. Build classlib + desktop host runner and run all 8 automated tests
python3 build.py test

# 4. Cross-compile ARMv5TE ELF and package MiyooCFW release zip
python3 build.py release                 # -> release/j2me-pocketgo-miyoo.zip
python3 build.py release --suffix uclibc # -> release/j2me-pocketgo-miyoo-uclibc.zip
```

Custom SDK paths: `J2ME_JAVA_HOME` (`JAVA_HOME`), `J2ME_ZIG`, `J2ME_MIYOO_TOOLCHAIN`, `J2ME_DYNAMIC_LINKER`.

### GitHub Actions CI & Releases
- [`.github/workflows/ci.yml`](.github/workflows/ci.yml): runs `8/8` host tests on `ubuntu-latest` and `windows-latest`, builds and verifies (`file` + `readelf`) ARMv5TE ELFs against both `miyoocfw/toolchain-shared-uclibc:latest` and `miyoocfw/toolchain-shared-musl:latest`.
- [`.github/workflows/release.yml`](.github/workflows/release.yml): on `v*` tag push, gates on `8/8` tests, builds both `uclibc` and `musl` SD packages + `SHA256SUMS.txt`, extracts release notes from `CHANGELOG.md`, and publishes a GitHub Release.

---

## Repository Layout

- [`build.py`](build.py) — cross-platform build, test runner, and MiyooCFW release packager
- [`tools/`](tools/) — [`sdk.py`](tools/sdk.py) (toolchain detector/installer), [`make_icon.py`](tools/make_icon.py), [`smoke_games.py`](tools/smoke_games.py)
- [`src/vm/`](src/vm/) — `Nano-Java` v2.0 JVM core (`interp.c`, `heap.c`, `thread.c`, `classfile.c`, `natives_lang.c`)
- [`src/midp/`](src/midp/) — RGB565 `gfx.c`, LCDUI/events/fonts, RMS, sandboxed JSR-75 `natives_fs.c`
- [`src/m3g/`](src/m3g/) — zero-copy bridge + fixed-point C++ JSR-184 (M3G) & Mascot Capsule v3 rasterizer
- [`src/audio/`](src/audio/) & [`src/third_party/opencore-amr/`](src/third_party/opencore-amr/) — integer mixer, MIDI synth, WAV, OpenCORE AMR-NB
- [`src/ui/`](src/ui/) — `.jar`/`.jad` launcher, pause menu, remapper, virtual numpad, `.ini` & auto-quirks
- [`src/platform/`](src/platform/) — shared `present.c` / `input_map.c` / `jad_util.c`, `miyoo/` (SDL 1.2 + `/dev/fb0`), `host/` (headless runner)
- [`classlib/src/`](classlib/src/) — CLDC 1.1, MIDP 2.0, Nokia UI, M3G, Mascot Capsule v3, Vendor/BT, JSR-75 Java classes
- [`tests/`](tests/) — 5 CLDC/JSR-75 Java tests + 3 MIDlet tests (`audio`, `game`, `ui`) + ARM micro-benchmark
- [`docs/`](docs/) — [`ARCHITECTURE.md`](docs/ARCHITECTURE.md), [`COMPATIBILITY.md`](docs/COMPATIBILITY.md)

---

## License

Copyright © 2026 **Grisha Goncharenko**.  
Licensed under the **PolyForm Noncommercial License 1.0.0** — free for personal, research, and noncommercial use with attribution. See [`LICENSE`](LICENSE).

Third-party components:
- **Nano-Java v2.0** (`src/vm/`, base `classlib/`, `synth.c`) — **CC0 1.0 Universal** (Public Domain, see [`LICENSE.Nano-Java`](LICENSE.Nano-Java))
- **OpenCORE AMR-NB** (`src/third_party/opencore-amr/`) — **Apache License 2.0**
