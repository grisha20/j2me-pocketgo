# Changelog

## v0.1.0 — 2026-12-18

### Initial Release — Standalone J2ME & Fixed-Point 3D Emulator for MiyooCFW
- **JVM Core (`src/vm/`):** based on `Nano-Java` v2.0 (`CC0-1.0`), tuned for ARM926EJ-S (`-marm -mcpu=arm926ej_s -mfloat-abi=soft`, no LTO, no `libstdc++`) with direct threaded dispatch (GCC computed gotos), inlined `push_frame`, cached `Field.is_wide`/`Method.frame_slots` (+29–39% interpreter speed on PocketGo v1 @ 696 MHz), and stack-dump deadlock diagnostics.
- **2D / Direct `/dev/fb0` / `ROT90` (`src/midp/`, `src/platform/`):** native RGB565 2D rasterizer with zero `float`/`double` (`gfx_arc` 25.2× faster than soft-float), direct `mmap(/dev/fb0)` presentation (`1.7 ms/f` 1:1) with `J2ME_NO_DIRECT_FB=1` fallback, 8×8 cache-tiled `ROT90 CCW` with `PLD` and auto-rotated D-Pad, flicker-free RAM-staged HUD/overlay compositing, and Linux VT reset (`miyoo_reset_vt`) before `SDL_Init`.
- **Fixed-Point 3D & Audio (`src/m3g/`, `src/audio/`, `src/third_party/opencore-amr/`):** zero-copy bridge (`ARRAY_DATA` direct pointers from non-moving GC heap) to the fixed-point **JSR-184 (M3G)** and **Mascot Capsule v3** software rasterizer (0 FPU), General MIDI synth, WAV (PCM/ADPCM/u-law/A-law), Nokia tone, and **OpenCORE AMR-NB** (`Apache-2.0`).
- **APIs & Stability (`classlib/`):** CLDC 1.1, MIDP 2.0, Nokia UI, Motorola/Samsung/Siemens vendor shims, JSR-82 Bluetooth stubs, sandboxed **JSR-75 (`FileConnection`)** (`<data_dir>/fs/`, rejects `..` traversal), and fixed upstream `Nano-Java` AB-BA lock inversion between `Display.LOCK` and `GameCanvas` (fixed Career freeze/exit in *Rally Master Pro 3D*).
- **Console UX (`src/ui/`):** built-in `.jar`/`.jad` launcher with lazy 22×22 manifest PNG icons and favorites (`2.25 MB` RSS), pause menu, button remapper, virtual `0–9 * #` numpad, `SELECT` hotkeys, per-game `.ini` + auto-quirks, and per-game persistent RMS saves.
- **Cross-Platform Build & CI (`build.py`, `tools/sdk.py`, `.github/workflows/`):** single-script build (`doctor`, `classlib`, `host`, `miyoo`, `test`, `release`) on Windows/Linux/macOS, 8/8 automated tests, and GitHub Actions CI/Release building verified ARMv5TE ELF packages for both `shared-uclibc` and `shared-musl` MiyooCFW toolchains.

### Verified on PocketGo v1 (`696 MHz`, MiyooCFW 2.0.0-beta, direct `/dev/fb0`)
- *Deep 3D*: **46.7 FPS** (`present 1.9 ms`, `6.0 MB RSS`)
- *Rally Master Pro 3D*: **19.3–22.1 FPS** 3D flyby / **50 FPS** menu (`present 1.8 ms`, `7.5 MB RSS`)
- *S.T.A.L.K.E.R. Mobile HD* (3.8 MB JAR): **13.6 FPS** 3D level (`present 2.3 ms`, `7.7 MB RSS`)
- *Galaxy on Fire 2*: **82–87 FPS** menu (`present 1.7 ms`, `7.6 MB RSS`); *Devil May Cry 3D* (Mascot v3, `ROT90`): **24.7 FPS** menu (`5.4 MB RSS`)
- 2D: *Aladdin 2* **33.3 FPS** (`3.4 MB RSS`), *Revival 2* **22.5 FPS** (`3.4 MB RSS`), *2 Fast 2 Furious* **21.4 FPS** (`4.8 MB RSS`), *Gothic 3* **10.2 FPS** cap (`3.8 MB RSS`)
