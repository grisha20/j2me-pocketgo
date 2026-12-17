# Changelog

## v0.1.0 - 2026-12-18

First release.

- Nano-Java v2.0 VM built for ARM926EJ-S with computed-goto dispatch.
- Integer-only RGB565 2D graphics, direct `/dev/fb0` output, tiled ROT90 for 240x320 games, `J2ME_NO_DIRECT_FB=1` falls back to `SDL_Flip`.
- JSR-184 (M3G) and Mascot Capsule v3 rendering without FPU.
- MIDI synth, WAV, Nokia tones and OpenCORE AMR-NB audio.
- CLDC 1.1, MIDP 2.0, Nokia UI, Motorola/Samsung/Siemens APIs, JSR-82 stubs, JSR-75 FileConnection limited to the emulator data folder.
- Fixed a lock ordering deadlock between `Display` and `GameCanvas` that froze some Fishlabs games (Rally Master Pro 3D career mode).
- Launcher with game icons and favorites, pause menu, key remapping, virtual keypad, per-game settings and saves.
- `build.py` for Windows, Linux and macOS, CI on Linux and Windows, release zips for uClibc and musl MiyooCFW toolchains.
