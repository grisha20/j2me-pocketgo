#!/usr/bin/env python3
"""Smoke-run real J2ME JARs on j2me_host.exe and convert PPM outputs to PNG."""

import os
import struct
import subprocess
import sys
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
WORKSPACE = ROOT.parent
EXE = ROOT / "build" / "host" / ("j2me_host.exe" if os.name == "nt" else "j2me_host")
CLASSLIB = ROOT / "build" / "classlib.jar"
PREV = ROOT / "build" / "previews"
GAMES_DIR = Path(os.environ.get("J2ME_GAMES_DIR", str(WORKSPACE / "jar2pocketgo" / "tests" / "game")))

CASES = [
    (
        "aladdin",
        "aladdin_2_the_new_adventure_320x240.jar",
        ["--screen", "320x240", "--scale", "fit", "--run-ms", "5000",
         "--keys", "1500:-6,1650:-6:up,3000:-5,3150:-5:up"],
    ),
    (
        "gothic3",
        "gothic3rus.jar",
        ["--screen", "240x320", "--scale", "rot90", "--run-ms", "5000",
         "--keys", "1500:-6,1650:-6:up,3000:-5,3150:-5:up"],
    ),
    (
        "f2f",
        "2-Fast-2-Furious_J2ME_EN_v052.jar",
        ["--screen", "176x208", "--scale", "fit", "--run-ms", "5000",
         "--keys", "1500:-6,1650:-6:up,3000:-5,3150:-5:up"],
    ),
    (
        "revival2",
        "Revival_2_320x240_S60v3-389502-mobiles24.jar",
        ["--screen", "320x240", "--scale", "fit", "--run-ms", "5000",
         "--keys", "1500:-6,1650:-6:up,3000:-5,3150:-5:up"],
    ),
    # Stage 4: heavy 3D games (M3G + Mascot Capsule v3)
    (
        "tomb",
        "1071_tomb_raider_und.jar",
        ["--screen", "240x320", "--scale", "rot90", "--run-ms", "6000",
         "--keys", "1500:-6,1650:-6:up,3000:-5,3150:-5:up,4500:-5,4650:-5:up"],
    ),
    (
        "gof2",
        "gof2_nokia_s40_by_inter_6233.jar",
        ["--screen", "320x240", "--scale", "fit", "--run-ms", "6000",
         "--keys", "1500:-6,1650:-6:up,3000:-5,3150:-5:up,4500:-5,4650:-5:up"],
    ),
    (
        "deep",
        "deep3dnokiarus.jar",
        ["--screen", "320x240", "--scale", "fit", "--run-ms", "6000",
         "--keys", "1500:-6,1650:-6:up,3000:-5,3150:-5:up,4500:-5,4650:-5:up"],
    ),
    (
        "stalker",
        "file3867_Stalker_HD.jar",
        ["--screen", "320x240", "--scale", "fit", "--run-ms", "6000",
         "--keys", "1500:-6,1650:-6:up,3000:-5,3150:-5:up,4500:-5,4650:-5:up"],
    ),
    (
        "rt2",
        "RacingTime2_m3g.jar",
        ["--screen", "240x320", "--scale", "rot90", "--heap", "12", "--run-ms", "6000",
         "--keys", "1500:-6,1650:-6:up,3000:-5,3150:-5:up,4500:-5,4650:-5:up"],
    ),
    (
        "dmc3d",
        "devil_may_cry_3d_240x320.jar",
        ["--screen", "240x320", "--scale", "rot90", "--run-ms", "6000",
         "--keys", "1500:-6,1650:-6:up,3000:-5,3150:-5:up,4500:-5,4650:-5:up"],
    ),
    (
        "fifa11",
        "fifa_2011_320x240_nokia_e71_s60v3.jar",
        ["--screen", "320x240", "--scale", "fit", "--run-ms", "6000",
         "--keys", "1500:-6,1650:-6:up,3000:-5,3150:-5:up,4500:-5,4650:-5:up"],
    ),
    (
        "rmp",
        "fishlabs_rmp_ru_n95_v1_0_1.jar",
        ["--screen", "320x240", "--scale", "fit", "--run-ms", "10000",
         "--keys", "1500:-6,1650:-6:up,3500:-5,3650:-5:up,5500:-5,5650:-5:up,7500:-5,7650:-5:up"],
    ),
]


def ppm_to_png(ppm_path: Path, png_path: Path) -> tuple[int, int]:
    data = ppm_path.read_bytes()
    i = 0
    tokens = []
    while len(tokens) < 4:
        while i < len(data) and data[i] in b" \t\r\n":
            i += 1
        if data[i : i + 1] == b"#":
            while i < len(data) and data[i] != 10:
                i += 1
            continue
        j = i
        while j < len(data) and data[j] not in b" \t\r\n":
            j += 1
        tokens.append(data[i:j].decode("ascii"))
        i = j
    if tokens[0] != "P6":
        raise ValueError(f"Unsupported PPM header: {tokens}")
    w, h = int(tokens[1]), int(tokens[2])
    i += 1
    rgb = data[i : i + w * h * 3]
    rows = bytearray()
    stride = w * 3
    for y in range(h):
        rows.append(0)
        rows.extend(rgb[y * stride : (y + 1) * stride])

    def chunk(tag: bytes, payload: bytes) -> bytes:
        c = tag + payload
        return struct.pack(">I", len(payload)) + c + struct.pack(">I", zlib.crc32(c) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    png = (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", ihdr)
        + chunk(b"IDAT", zlib.compress(bytes(rows), 6))
        + chunk(b"IEND", b"")
    )
    png_path.write_bytes(png)
    return w, h


def main() -> int:
    PREV.mkdir(parents=True, exist_ok=True)
    only = set(sys.argv[1:])

    for name in ("midlet-game.ppm", "midlet-ui.ppm"):
        p = ROOT / "build" / "tests" / name
        if p.exists() and not only:
            out = PREV / name.replace(".ppm", ".png")
            w, h = ppm_to_png(p, out)
            print(f"[test-shot] {out.name} ({w}x{h})")

    for tag, jar, extra in CASES:
        if only and tag not in only:
            continue
        jar_path = GAMES_DIR / jar
        if not jar_path.exists():
            print(f"[SKIP] missing {jar_path}")
            continue
        raw_ppm = PREV / f"{tag}_raw.ppm"
        pres_ppm = PREV / f"{tag}_present.ppm"
        rms_dir = PREV / f"rms_{tag}"
        rms_dir.mkdir(exist_ok=True)
        for p in (raw_ppm, pres_ppm):
            if p.exists():
                p.unlink()
        cmd = [
            str(EXE),
            "--classlib",
            str(CLASSLIB),
            "--data",
            str(rms_dir),
            "--screenshot",
            str(raw_ppm),
            "--present-shot",
            str(pres_ppm),
            "--debug-hud",
            *extra,
            str(jar_path),
        ]
        print(f"\n=== {tag}: {jar} ===")
        try:
            r = subprocess.run(cmd, capture_output=True, text=True, timeout=30)
            print(f"rc={r.returncode}")
            if r.stdout.strip():
                print("stdout:", r.stdout.strip()[:1500])
            if r.stderr.strip():
                print("stderr:", r.stderr.strip()[:1500])
        except subprocess.TimeoutExpired:
            print("TIMEOUT (30s)")

        for p in (raw_ppm, pres_ppm):
            if p.exists() and p.stat().st_size > 16:
                out = p.with_suffix(".png")
                w, h = ppm_to_png(p, out)
                print(f"  saved {out.name} ({w}x{h}, {out.stat().st_size} B)")
            else:
                print(f"  MISSING {p.name}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
