#!/usr/bin/env python3
"""Generate crisp 32x32 RGBA pixel-art icon for MiyooCFW gmenu2x."""

import struct
import zlib
from pathlib import Path

W, H = 32, 32

# Palette (RGBA)
PAL = {
    ".": (0, 0, 0, 0),
    "b": (18, 28, 48, 255),      # dark navy border
    "n": (26, 44, 76, 255),      # navy bg
    "d": (36, 62, 104, 255),     # lighter navy top
    "c": (56, 189, 248, 255),    # cyan accent / rim
    "w": (244, 248, 255, 255),   # crisp white cup
    "s": (196, 214, 236, 255),   # cup shadow
    "o": (251, 146, 60, 255),    # Java orange steam / badge
    "y": (253, 224, 71, 255),    # bright yellow spark
    "r": (239, 68, 68, 255),     # warm red steam base
    "g": (74, 222, 128, 255),    # green LED / pixel
}

ART = [
    "....bbbbbbbbbbbbbbbbbbbbbbbb....",
    "..bbddddddddddddddddddddddddbb..",
    ".bddddddddddddddddddddddddddddb.",
    ".bdccccccccccccccccccccccccccdb.",
    "bdcnnnnnnnnnnnnnnnnnnnnnnnnnncdb",
    "bdcnnnnnnnnnyonnnnnnnnnnnnnnncdb",
    "bdcnnnnnnnnoooonnnnyonnnnnnnncdb",
    "bdcnnnnnnnnoronnnnooonnnnnnnncdb",
    "bdcnnnnnnnnroonnnnoronnnnnnnncdb",
    "bdcnnnnnnnnnrronnnronnnnnnnnncdb",
    "bdcnnnnnnnnnnnnnnnnnnnnnnnnnncdb",
    "bdcnnnnnnwwwwwwwwwwwwnnnnnnnncdb",
    "bdcnnnnnnwwwwwwwwwwwwwwwnnnnncdb",
    "bdcnnnnnnwwssssssssswwnnwwnnncdb",
    "bdcnnnnnnwwwwwwwwwwwwwnnwwnnncdb",
    "bdcnnnnnnwwwwwwwwwwwwwnnwwnnncdb",
    "bdcnnnnnnwwssssssssswwnnwwnnncdb",
    "bdcnnnnnnwwwwwwwwwwwwwwwwnnnncdb",
    "bdcnnnnnnwwwwwwwwwwwwwwnnnnnncdb",
    "bdcnnnnnnnwwwwwwwwwwsnnnnnnnncdb",
    "bdcnnnnnnnnsssssssssnnnnnnnnncdb",
    "bdcnnnnnncccccccccccccnnnnnnncdb",
    "bdcnnnnnnnnnnnnnnnnnnnnnnnnnncdb",
    "bdcnnnnyyynnyyynnynnnynyyyynncdb",
    "bdcnnnnnnynnnnnynyynyynynnnnncdb",
    "bdcnnnnnnynnyyynnynynynyyynnncdb",
    "bdcnnnnynynynnnnnynnnynynnnnncdb",
    "bdcnnnnnynnyyyynnynnnynyyyynncdb",
    ".bdccccccccccccccccccccccccccdb.",
    ".bnnnnnnnnnnnnnnnnnnnnnnnnnnnnb.",
    "..bbnnnnnnnnnnnnnnnnnnnnnnnnbb..",
    "....bbbbbbbbbbbbbbbbbbbbbbbb....",
]

assert len(ART) == H and all(len(row) == W for row in ART)


def write_png_rgba(path: Path, pixels: bytes, w: int, h: int):
    rows = bytearray()
    stride = w * 4
    for y in range(h):
        rows.append(0)
        rows.extend(pixels[y * stride : (y + 1) * stride])

    def chunk(tag: bytes, payload: bytes) -> bytes:
        c = tag + payload
        return struct.pack(">I", len(payload)) + c + struct.pack(">I", zlib.crc32(c) & 0xFFFFFFFF)

    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    png = (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", ihdr)
        + chunk(b"IDAT", zlib.compress(bytes(rows), 9))
        + chunk(b"IEND", b"")
    )
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(png)


def main():
    buf = bytearray()
    for row in ART:
        for ch in row:
            buf.extend(PAL[ch])
    out = Path(__file__).resolve().parent.parent / "assets" / "j2me-pocketgo.png"
    write_png_rgba(out, bytes(buf), W, H)
    print(f"Generated {out} ({out.stat().st_size} B)")


if __name__ == "__main__":
    main()
