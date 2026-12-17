package com.mascotcapsule.micro3d.v3;

import jar2pocketgo.NativeBridge;
import jar2pocketgo.PakResources;
import javax.microedition.lcdui.Image;

public class Texture {
    private Image opaqueImg;
    private Image colorkeyImg;

    public Texture(byte[] b, boolean isForModel) {
        decodeIntoSelf(b);
        if (this.opaqueImg == null && this.colorkeyImg == null) {
            NativeBridge.logOnce(510, "MascotCapsule Texture: unsupported or empty texture format");
        }
    }

    public Texture(String name, boolean isForModel) {
        if (name != null) {
            byte[] raw = PakResources.readAllBytes(name);
            if (raw == null && !name.startsWith("/")) raw = PakResources.readAllBytes("/" + name);
            if (raw != null) {
                decodeIntoSelf(raw);
            } else {
                try {
                    Image im = Image.createImage(name.startsWith("/") ? name : "/" + name);
                    this.opaqueImg = im;
                    this.colorkeyImg = im;
                } catch (Throwable ignored) {}
            }
        }
    }

    private void decodeIntoSelf(byte[] b) {
        if (b == null || b.length == 0) return;
        /* Mascot Capsule 8-bit paletted BMP:
           - opaqueImg: index 0 keeps its RGB color (no alpha cutout -> used for opaque polygons)
           - colorkeyImg: index 0 has alpha=0 (used ONLY for polygons with TRANSPARENT bit or PATTR_COLORKEY) */
        if (b.length >= 26 && b[0] == 'B' && b[1] == 'M') {
            if (decodeBmp8Pair(b)) return;
        }
        try {
            Image im = Image.createImage(b, 0, b.length);
            this.opaqueImg = im;
            this.colorkeyImg = im;
        } catch (Throwable ignored) {}
    }

    private static int readU16LE(byte[] b, int p) {
        return (b[p] & 0xFF) | ((b[p + 1] & 0xFF) << 8);
    }

    private static int readS32LE(byte[] b, int p) {
        return (b[p] & 0xFF)
             | ((b[p + 1] & 0xFF) << 8)
             | ((b[p + 2] & 0xFF) << 16)
             | ((b[p + 3] & 0xFF) << 24);
    }

    private boolean decodeBmp8Pair(byte[] b) {
        int rasterOffset = readS32LE(b, 10);
        int dibSize = readS32LE(b, 14);
        int w, h, bpp, palEntrySize;
        boolean bottomUp = true;
        if (dibSize == 12 && b.length >= 26) {
            w = readU16LE(b, 18);
            h = readU16LE(b, 20);
            bpp = readU16LE(b, 24);
            palEntrySize = 3;
        } else if (dibSize >= 40 && b.length >= 54) {
            w = readS32LE(b, 18);
            int rawH = readS32LE(b, 22);
            if (rawH < 0) { h = -rawH; bottomUp = false; } else { h = rawH; }
            bpp = readU16LE(b, 28);
            int comp = readS32LE(b, 30);
            if (comp != 0) return false;
            palEntrySize = 4;
        } else {
            return false;
        }
        if (bpp != 8 || w <= 0 || h <= 0 || w > 1024 || h > 1024) return false;
        int palOff = 14 + dibSize;
        int stride = (w + 3) & ~3;
        if (rasterOffset < 0 || rasterOffset + stride * h > b.length) return false;

        int[] palOpaque = new int[256];
        for (int i = 0; i < 256; i++) {
            int po = palOff + i * palEntrySize;
            if (po + 2 < b.length) {
                int bl = b[po] & 0xFF;
                int gr = b[po + 1] & 0xFF;
                int rd = b[po + 2] & 0xFF;
                palOpaque[i] = 0xFF000000 | (rd << 16) | (gr << 8) | bl;
            } else {
                palOpaque[i] = 0xFF000000;
            }
        }

        int total = w * h;
        int[] argb = new int[total];
        boolean hasZero = false;
        for (int y = 0; y < h; y++) {
            int srcRow = rasterOffset + (bottomUp ? (h - 1 - y) : y) * stride;
            int dstRow = y * w;
            for (int x = 0; x < w; x++) {
                int idx = b[srcRow + x] & 0xFF;
                if (idx == 0) hasZero = true;
                argb[dstRow + x] = palOpaque[idx];
            }
        }
        this.opaqueImg = Image.createRGBImage(argb, w, h, false);

        if (hasZero) {
            for (int y = 0; y < h; y++) {
                int srcRow = rasterOffset + (bottomUp ? (h - 1 - y) : y) * stride;
                int dstRow = y * w;
                for (int x = 0; x < w; x++) {
                    if ((b[srcRow + x] & 0xFF) == 0) {
                        argb[dstRow + x] = 0x00000000;
                    }
                }
            }
            this.colorkeyImg = Image.createRGBImage(argb, w, h, true);
        } else {
            this.colorkeyImg = this.opaqueImg;
        }
        return true;
    }

    public final void dispose() {
        if (colorkeyImg != null && colorkeyImg != opaqueImg) {
            colorkeyImg.dispose();
        }
        if (opaqueImg != null) {
            opaqueImg.dispose();
        }
        opaqueImg = null;
        colorkeyImg = null;
    }

    public int internalHandle() {
        return opaqueImg != null ? opaqueImg.internalHandle() : 0;
    }

    public int internalOpaqueHandle() {
        return opaqueImg != null ? opaqueImg.internalHandle() : 0;
    }

    public int internalColorkeyHandle() {
        return colorkeyImg != null ? colorkeyImg.internalHandle() : internalOpaqueHandle();
    }

    public int internalWidth() {
        return opaqueImg != null ? opaqueImg.getWidth() : 0;
    }

    public int internalHeight() {
        return opaqueImg != null ? opaqueImg.getHeight() : 0;
    }
}
