package com.mascotcapsule.micro3d.v3;

import jar2pocketgo.Native3DBridge;
import jar2pocketgo.NativeBridge;
import jar2pocketgo.PakResources;
import org.teavm.interop.Address;

public class Figure {
    private static final int[] V2_BITS = new int[] { 8, 10, 13, 16 };
    private static final int[] POOL_NORMALS = new int[] { 0, 0, 4096, 0, 0, -4096, 0, 0 };

    private Texture[] textures = new Texture[0];
    private int selectedTex = 0;
    int numPatterns = 1;
    int numTexSlots = 1;
    private int activePattern = 0;
    private int dynamicPattern = 0;

    /* Bone-local geometry and skeleton for live MTRA skinning */
    private int numVerts;
    private short[] vXyz;
    private short[] nXyz;
    private int numBones;
    private int[] boneSegVerts;
    private int[] boneParent;
    private int[] bindBoneMats412;
    private int[] scratchBoneMats412;
    private int[] worldBoneMats412;
    private int[] wXyz;
    private short[] wnXyz;
    private int lastIndexMask = Integer.MIN_VALUE;
    private int cachedBucketMask = Integer.MIN_VALUE;
    private short[][] cachedCBucketIdx;
    private short[][] cachedTBucketSlotIdx;

    /* Colored triangle source references + flattened Q16.16 buffers */
    private int cTriCount;
    private int[] cTriV;      /* unique colored vertex source index (into vXyz/nXyz) */
    private short[] cTriIdx;  /* 3 indices into cPosQ16 per tri */
    private int[] cTriPat;    /* pattern bitmask (0 = always visible) */
    private byte[] cTriBucket;/* material bucket 0..9 */
    int cBucketMask;
    int[] cPosQ16;
    int[] cColorsArgb;
    short[] cNormsQ14;
    short[] cIndicesU16;
    int cVertCount;
    int cIdxCount;

    /* Textured triangle source references + flattened Q16.16 buffers */
    private int tTriCount;
    private int[] tTriV;      /* unique textured vertex source index (into vXyz/nXyz) */
    private short[] tTriIdx;  /* 3 indices into tPosQ16 per tri */
    private int[] tTriPat;    /* pattern bitmask */
    private int[] tTriTex;    /* texture slot index */
    private byte[] tTriBucket;/* material bucket 0..9 */
    int tBucketMask;
    int[] tPosQ16;
    short[] tNormsQ14;
    short[] tIndicesU16;
    int[] tUvPx;
    int[] tUvQ16;
    int lastTexW = -1;
    int lastTexH = -1;
    int tVertCount;
    int tIdxCount;

    /* Posture cache to skip redundant skinning */
    private ActionTable lastAct;
    private int lastActionIdx = -1;
    private int lastFrameQ16 = Integer.MIN_VALUE;

    public Figure(byte[] b) {
        if (b == null) throw new NullPointerException();
        parseMbac(b);
    }

    public Figure(String name) {
        if (name == null) throw new NullPointerException();
        byte[] data = PakResources.readAllBytes(name);
        if (data == null && !name.startsWith("/")) {
            data = PakResources.readAllBytes("/" + name);
        }
        if (data != null) {
            parseMbac(data);
        } else {
            NativeBridge.logOnce(512, "MascotCapsule Figure resource not found: " + name);
        }
    }

    public void setPosture(ActionTable act, int action, int frame) {
        if (act == null || numBones <= 0 || numVerts <= 0) return;
        if (act == lastAct && action == lastActionIdx && frame == lastFrameQ16) return;
        lastAct = act;
        lastActionIdx = action;
        lastFrameQ16 = frame;

        if (scratchBoneMats412 == null || scratchBoneMats412.length < numBones * 12) {
            scratchBoneMats412 = new int[numBones * 12];
        }
        if (act.evaluateFrame(action, frame, scratchBoneMats412)) {
            int dp = act.getDynamicPattern(action, frame);
            this.dynamicPattern = (dp >= 0) ? dp : 0;
            applyBonePose(scratchBoneMats412);
        }
    }

    public void setTexture(Texture tex) {
        if (tex == null) throw new NullPointerException();
        this.textures = new Texture[] { tex };
        this.selectedTex = 0;
    }

    public void setTexture(Texture[] tex) {
        if (tex == null) throw new NullPointerException();
        this.textures = tex;
        this.selectedTex = 0;
    }

    public Texture getTexture() {
        if (textures.length == 0) return null;
        return (selectedTex >= 0 && selectedTex < textures.length) ? textures[selectedTex] : textures[0];
    }

    Texture getTextureAt(int slot) {
        if (textures.length == 0) return null;
        if (slot >= 0 && slot < textures.length && textures[slot] != null) return textures[slot];
        return getTexture();
    }

    public int getNumTextures() { return textures.length; }
    public int getNumPattern() { return numPatterns; }

    public void selectTexture(int idx) {
        if (idx >= 0 && idx < textures.length) this.selectedTex = idx;
    }

    public void setPattern(int pattern) {
        if (this.activePattern != pattern) {
            this.activePattern = pattern;
            rebuildActiveIndices();
        }
    }

    public int getPattern() { return activePattern; }
    public void dispose() {}

    int[] getNormalizedUvQ16(int texW, int texH) {
        if (tUvPx == null || tVertCount <= 0 || texW <= 0 || texH <= 0) return null;
        if (tUvQ16 != null && lastTexW == texW && lastTexH == texH) return tUvQ16;
        if (tUvQ16 == null || tUvQ16.length < tVertCount * 2) {
            tUvQ16 = new int[tVertCount * 2];
        }
        for (int i = 0; i < tVertCount; i++) {
            tUvQ16[i * 2]     = (tUvPx[i * 2] << 16) / texW;
            tUvQ16[i * 2 + 1] = (tUvPx[i * 2 + 1] << 16) / texH;
        }
        lastTexW = texW;
        lastTexH = texH;
        return tUvQ16;
    }

    private static byte encodeMatBucket(int mat) {
        int colorkey = (mat & 1) != 0 ? 1 : 0;
        int blend = (mat >> 1) & 3; /* 0=normal, 1=half, 2=add, 3=sub */
        int dbl = (mat & 0x10) != 0 ? 1 : 0;
        if (blend == 0) {
            /* 0: opaque single, 1: opaque double, 2: colorkey single, 3: colorkey double */
            return (byte) ((colorkey << 1) | dbl);
        }
        /* 4: half, 5: half+ck, 6: add, 7: add+ck, 8: sub, 9: sub+ck */
        return (byte) (4 + ((blend - 1) << 1) + colorkey);
    }

    private void ensureBucketCache() {
        int mask = activePattern | dynamicPattern;
        if (cachedBucketMask == mask) return;
        cachedBucketMask = mask;
        if (cTriCount > 0 && cBucketMask != 1) {
            if (cachedCBucketIdx == null) cachedCBucketIdx = new short[10][];
            for (int bkt = 0; bkt < 10; bkt++) {
                if ((cBucketMask & (1 << bkt)) == 0) {
                    cachedCBucketIdx[bkt] = null;
                    continue;
                }
                int cnt = buildColoredIndicesForBucket(bkt, cIndicesU16);
                if (cnt >= 3) {
                    short[] arr = new short[cnt];
                    System.arraycopy(cIndicesU16, 0, arr, 0, cnt);
                    cachedCBucketIdx[bkt] = arr;
                } else {
                    cachedCBucketIdx[bkt] = null;
                }
            }
        }
        int slots = Math.max(1, numTexSlots);
        if (tTriCount > 0 && !(slots <= 1 && tBucketMask == 1)) {
            int total = 10 * slots;
            if (cachedTBucketSlotIdx == null || cachedTBucketSlotIdx.length < total) {
                cachedTBucketSlotIdx = new short[total][];
            }
            for (int bkt = 0; bkt < 10; bkt++) {
                boolean active = (tBucketMask & (1 << bkt)) != 0;
                for (int slot = 0; slot < slots; slot++) {
                    int key = bkt * slots + slot;
                    if (!active) {
                        cachedTBucketSlotIdx[key] = null;
                        continue;
                    }
                    int cnt = buildIndicesForTexBucket(slot, bkt, tIndicesU16);
                    if (cnt >= 3) {
                        short[] arr = new short[cnt];
                        System.arraycopy(tIndicesU16, 0, arr, 0, cnt);
                        cachedTBucketSlotIdx[key] = arr;
                    } else {
                        cachedTBucketSlotIdx[key] = null;
                    }
                }
            }
        }
    }

    short[] getColoredIndicesForBucket(int bucket) {
        if (bucket < 0 || bucket >= 10) return null;
        ensureBucketCache();
        return cachedCBucketIdx != null ? cachedCBucketIdx[bucket] : null;
    }

    short[] getIndicesForTexBucket(int texSlot, int bucket) {
        int slots = Math.max(1, numTexSlots);
        if (bucket < 0 || bucket >= 10 || texSlot < 0 || texSlot >= slots) return null;
        ensureBucketCache();
        return cachedTBucketSlotIdx != null ? cachedTBucketSlotIdx[bucket * slots + texSlot] : null;
    }

    int buildColoredIndicesForBucket(int bucket, short[] outIdx) {
        if (cTriCount <= 0 || cTriBucket == null || cTriIdx == null) return 0;
        int mask = activePattern | dynamicPattern;
        int out = 0;
        for (int t = 0; t < cTriCount; t++) {
            if (cTriBucket[t] != bucket) continue;
            int p = cTriPat[t];
            if (p != 0 && (p & mask) == 0) continue;
            int b = t * 3;
            outIdx[out++] = cTriIdx[b];
            outIdx[out++] = cTriIdx[b + 1];
            outIdx[out++] = cTriIdx[b + 2];
        }
        return out;
    }

    int buildIndicesForTexBucket(int texSlot, int bucket, short[] outIdx) {
        if (tTriCount <= 0 || tTriTex == null || tTriBucket == null || tTriIdx == null) return 0;
        int mask = activePattern | dynamicPattern;
        int out = 0;
        for (int t = 0; t < tTriCount; t++) {
            if (tTriTex[t] != texSlot) continue;
            if (tTriBucket[t] != bucket) continue;
            int p = tTriPat[t];
            if (p != 0 && (p & mask) == 0) continue;
            int b = t * 3;
            outIdx[out++] = tTriIdx[b];
            outIdx[out++] = tTriIdx[b + 1];
            outIdx[out++] = tTriIdx[b + 2];
        }
        return out;
    }

    private void rebuildActiveIndices() {
        int mask = activePattern | dynamicPattern;
        lastIndexMask = mask;
        if (cTriCount > 0 && cIndicesU16 != null && cTriIdx != null) {
            int out = 0;
            for (int t = 0; t < cTriCount; t++) {
                int p = cTriPat[t];
                if (p != 0 && (p & mask) == 0) continue;
                int b = t * 3;
                cIndicesU16[out++] = cTriIdx[b];
                cIndicesU16[out++] = cTriIdx[b + 1];
                cIndicesU16[out++] = cTriIdx[b + 2];
            }
            cIdxCount = out;
        }
        if (tTriCount > 0 && tIndicesU16 != null && tTriIdx != null) {
            int out = 0;
            for (int t = 0; t < tTriCount; t++) {
                int p = tTriPat[t];
                if (p != 0 && (p & mask) == 0) continue;
                int b = t * 3;
                tIndicesU16[out++] = tTriIdx[b];
                tIndicesU16[out++] = tTriIdx[b + 1];
                tIndicesU16[out++] = tTriIdx[b + 2];
            }
            tIdxCount = out;
        }
    }

    private void applyBonePose(int[] actionMats412) {
        if (numVerts <= 0 || vXyz == null || wXyz == null) return;
        Native3DBridge.mascotSkin(
            numBones,
            boneSegVerts != null ? Address.ofData(boneSegVerts) : Address.fromInt(0),
            boneParent != null ? Address.ofData(boneParent) : Address.fromInt(0),
            bindBoneMats412 != null ? Address.ofData(bindBoneMats412) : Address.fromInt(0),
            actionMats412 != null ? Address.ofData(actionMats412) : Address.fromInt(0),
            worldBoneMats412 != null ? Address.ofData(worldBoneMats412) : Address.fromInt(0),
            numVerts,
            Address.ofData(vXyz),
            nXyz != null ? Address.ofData(nXyz) : Address.fromInt(0),
            Address.ofData(wXyz),
            wnXyz != null ? Address.ofData(wnXyz) : Address.fromInt(0),
            cTriV != null ? Address.ofData(cTriV) : Address.fromInt(0),
            cVertCount,
            cPosQ16 != null ? Address.ofData(cPosQ16) : Address.fromInt(0),
            cNormsQ14 != null ? Address.ofData(cNormsQ14) : Address.fromInt(0),
            tTriV != null ? Address.ofData(tTriV) : Address.fromInt(0),
            tVertCount,
            tPosQ16 != null ? Address.ofData(tPosQ16) : Address.fromInt(0),
            tNormsQ14 != null ? Address.ofData(tNormsQ14) : Address.fromInt(0));

        int mask = activePattern | dynamicPattern;
        if (mask != lastIndexMask) {
            rebuildActiveIndices();
        }
    }

    private void parseMbac(byte[] data) {
        if (data.length < 16 || data[0] != 'M' || data[1] != 'B') {
            NativeBridge.logOnce(513, "MascotCapsule Figure: invalid MBAC header");
            return;
        }
        BitReader r = new BitReader(data);
        r.pos = 2;
        int ver = r.u8();
        int pad = r.u8();
        if (pad != 0 || ver < 2 || ver > 5) {
            NativeBridge.logOnce(514, "MascotCapsule Figure: unsupported MBAC version " + ver);
            return;
        }

        int vfmt, nfmt, pfmt, bfmt;
        if (ver > 3) {
            vfmt = r.u8(); nfmt = r.u8(); pfmt = r.u8(); bfmt = r.u8();
        } else {
            vfmt = 1; nfmt = 0; pfmt = 1; bfmt = 1;
        }
        if (bfmt != 1) return;

        int nv = r.u16();
        int numPolyT3 = r.u16();
        int numPolyT4 = r.u16();
        int nb = r.u16();

        int numPolyC3 = 0, numPolyC4 = 0, numTextures = 1, numColors = 0;
        this.numPatterns = 1;
        if (pfmt >= 3) {
            numPolyC3 = r.u16();
            numPolyC4 = r.u16();
            numTextures = r.u16();
            this.numPatterns = r.u16();
            numColors = r.u16();
        }
        if (nv <= 0 || nv > 21845) return;
        this.numVerts = nv;
        this.numBones = nb;
        this.numTexSlots = Math.max(1, numTextures);

        int[][][] patterns = new int[numPatterns][numTextures + 1][2];
        if (ver == 5) {
            for (int i = 0; i < numPatterns; i++) {
                patterns[i][0][0] = r.u16();
                patterns[i][0][1] = r.u16();
                for (int j = 1; j <= numTextures; j++) {
                    patterns[i][j][0] = r.u16();
                    patterns[i][j][1] = r.u16();
                }
            }
        } else {
            patterns[0][0][0] = numPolyC3;
            patterns[0][0][1] = numPolyC4;
            if (numTextures > 0) {
                patterns[0][1][0] = numPolyT3;
                patterns[0][1][1] = numPolyT4;
            }
        }

        /* 1. Vertices */
        vXyz = new short[nv * 3];
        if (vfmt == 1) {
            for (int i = 0; i < nv; i++) {
                int o = i * 3;
                vXyz[o] = (short) r.s16(); vXyz[o + 1] = (short) r.s16(); vXyz[o + 2] = (short) r.s16();
            }
        } else if (vfmt == 2) {
            int got = 0;
            while (got < nv) {
                int chunk = r.ubits(8);
                int bits = V2_BITS[(chunk >> 6) & 3];
                int cnt = (chunk & 0x3F) + 1;
                for (int i = 0; i < cnt && got < nv; i++, got++) {
                    int o = got * 3;
                    vXyz[o] = (short) r.sbits(bits); vXyz[o + 1] = (short) r.sbits(bits); vXyz[o + 2] = (short) r.sbits(bits);
                }
            }
        } else {
            return;
        }
        r.clearCache();

        /* 2. Normals */
        if (nfmt == 1) {
            nXyz = new short[nv * 3];
            for (int i = 0; i < nv; i++) {
                int o = i * 3;
                nXyz[o] = (short) r.s16(); nXyz[o + 1] = (short) r.s16(); nXyz[o + 2] = (short) r.s16();
            }
        } else if (nfmt == 2) {
            nXyz = new short[nv * 3];
            for (int i = 0; i < nv; i++) {
                int o = i * 3;
                int x = r.ubits(7);
                if (x == 64) {
                    int type = r.ubits(3);
                    if (type > 5) type = 0;
                    nXyz[o + 2] = (short) POOL_NORMALS[type];
                    nXyz[o + 1] = (short) POOL_NORMALS[type + 1];
                    nXyz[o]     = (short) POOL_NORMALS[type + 2];
                } else {
                    int sx = (x << 25) >> 19;
                    int sy = (r.ubits(7) << 25) >> 19;
                    int sign = r.ubits(1);
                    int dq = 4096 * 4096 - sx * sx - sy * sy;
                    int sz = dq > 0 ? (int) Math.sqrt(dq) : 0;
                    if (sign == 1) sz = -sz;
                    nXyz[o] = (short) sx; nXyz[o + 1] = (short) sy; nXyz[o + 2] = (short) sz;
                }
            }
        }
        r.clearCache();

        /* Assign pattern & texture index to each polygon C3/C4 and T3/T4 */
        int[] polyCPat = new int[numPolyC3 + numPolyC4];
        int[] polyTPat = new int[numPolyT3 + numPolyT4];
        int[] polyTTex = new int[numPolyT3 + numPolyT4];
        int c3i = 0, c4i = numPolyC3, t3i = 0, t4i = numPolyT3;
        for (int p = 0; p < numPatterns; p++) {
            int pBit = (p == 0) ? 0 : (1 << p);
            int cnt = patterns[p][0][0];
            for (int k = 0; k < cnt && c3i < polyCPat.length; k++) polyCPat[c3i++] = pBit;
            cnt = patterns[p][0][1];
            for (int k = 0; k < cnt && c4i < polyCPat.length; k++) polyCPat[c4i++] = pBit;
            for (int j = 0; j < numTextures; j++) {
                cnt = patterns[p][j + 1][0];
                for (int k = 0; k < cnt && t3i < polyTPat.length; k++) { polyTPat[t3i] = pBit; polyTTex[t3i] = j; t3i++; }
                cnt = patterns[p][j + 1][1];
                for (int k = 0; k < cnt && t4i < polyTPat.length; k++) { polyTPat[t4i] = pBit; polyTTex[t4i] = j; t4i++; }
            }
        }

        /* 3. Colored polygons */
        int totalC = numPolyC3 + numPolyC4;
        if (totalC > 0) {
            int matBits = r.u8();
            int vidxBits = r.u8();
            int colBits = r.u8();
            int cidBits = r.u8();
            r.u8();
            int[] palette = new int[Math.max(1, numColors)];
            for (int i = 0; i < numColors; i++) {
                int cr = r.ubits(colBits), cg = r.ubits(colBits), cb = r.ubits(colBits);
                if (colBits < 8 && colBits > 0) {
                    cr <<= (8 - colBits); cg <<= (8 - colBits); cb <<= (8 - colBits);
                }
                palette[i] = 0xFF000000 | ((cr & 0xFF) << 16) | ((cg & 0xFF) << 8) | (cb & 0xFF);
            }
            int maxCTri = numPolyC3 + numPolyC4 * 2;
            int[] rawCTriV = new int[maxCTri * 3];
            cTriPat = new int[maxCTri];
            cTriBucket = new byte[maxCTri];
            int[] rawCCols = new int[maxCTri * 3];
            cTriCount = 0;
            cBucketMask = 0;
            for (int i = 0; i < numPolyC3; i++) {
                int mat = r.ubits(matBits);
                byte bkt = encodeMatBucket(mat & ~1); /* colored polys have no texture colorkey */
                cBucketMask |= (1 << bkt);
                int a = r.ubits(vidxBits), b = r.ubits(vidxBits), c = r.ubits(vidxBits);
                int cid = r.ubits(cidBits);
                int col = (cid >= 0 && cid < palette.length) ? palette[cid] : 0xFFFFFFFF;
                if (a < nv && b < nv && c < nv) {
                    int o = cTriCount * 3;
                    rawCTriV[o] = a; rawCTriV[o + 1] = b; rawCTriV[o + 2] = c;
                    rawCCols[o] = col; rawCCols[o + 1] = col; rawCCols[o + 2] = col;
                    cTriPat[cTriCount] = polyCPat[i];
                    cTriBucket[cTriCount] = bkt;
                    cTriCount++;
                }
            }
            for (int i = 0; i < numPolyC4; i++) {
                int mat = r.ubits(matBits);
                byte bkt = encodeMatBucket(mat & ~1);
                cBucketMask |= (1 << bkt);
                int a = r.ubits(vidxBits), b = r.ubits(vidxBits), c = r.ubits(vidxBits), d = r.ubits(vidxBits);
                int cid = r.ubits(cidBits);
                int col = (cid >= 0 && cid < palette.length) ? palette[cid] : 0xFFFFFFFF;
                int pat = polyCPat[numPolyC3 + i];
                if (a < nv && b < nv && c < nv && d < nv) {
                    int o = cTriCount * 3;
                    rawCTriV[o] = a; rawCTriV[o + 1] = b; rawCTriV[o + 2] = c;
                    rawCCols[o] = col; rawCCols[o + 1] = col; rawCCols[o + 2] = col;
                    cTriPat[cTriCount] = pat;
                    cTriBucket[cTriCount] = bkt;
                    cTriCount++;
                    o = cTriCount * 3;
                    /* MBAC quads use Z-strip order (a,b,c,d): tris are (a,b,c) and (b,d,c) */
                    rawCTriV[o] = b; rawCTriV[o + 1] = d; rawCTriV[o + 2] = c;
                    rawCCols[o] = col; rawCCols[o + 1] = col; rawCCols[o + 2] = col;
                    cTriPat[cTriCount] = pat;
                    cTriBucket[cTriCount] = bkt;
                    cTriCount++;
                }
            }
            int rawCN = cTriCount * 3;
            cTriIdx = new short[rawCN];
            cIndicesU16 = new short[rawCN];
            if (rawCN > 0) {
                int cap = 16;
                while (cap < rawCN * 2) cap <<= 1;
                int mask = cap - 1;
                int[] ht = new int[cap];
                int[] tmpV = new int[rawCN];
                int[] tmpCol = new int[rawCN];
                int uCnt = 0;
                for (int i = 0; i < rawCN; i++) {
                    int vi = rawCTriV[i];
                    int col = rawCCols[i];
                    int h = (vi * 0x9E3779B1) ^ col;
                    h ^= (h >>> 16);
                    int slot = h & mask;
                    int found = -1;
                    while (true) {
                        int entry = ht[slot];
                        if (entry == 0) break;
                        int idx = entry - 1;
                        if (tmpV[idx] == vi && tmpCol[idx] == col) {
                            found = idx;
                            break;
                        }
                        slot = (slot + 1) & mask;
                    }
                    if (found < 0) {
                        if (uCnt >= 65535) {
                            uCnt = -1;
                            break;
                        }
                        found = uCnt++;
                        tmpV[found] = vi;
                        tmpCol[found] = col;
                        ht[slot] = found + 1;
                    }
                    cTriIdx[i] = (short) found;
                }
                if (uCnt > 0) {
                    cVertCount = uCnt;
                    cTriV = new int[uCnt];
                    cColorsArgb = new int[uCnt];
                    System.arraycopy(tmpV, 0, cTriV, 0, uCnt);
                    System.arraycopy(tmpCol, 0, cColorsArgb, 0, uCnt);
                } else {
                    cVertCount = rawCN;
                    cTriV = rawCTriV;
                    cColorsArgb = rawCCols;
                    for (int i = 0; i < rawCN; i++) cTriIdx[i] = (short) i;
                }
            } else {
                cVertCount = 0;
                cTriV = rawCTriV;
                cColorsArgb = rawCCols;
            }
            cPosQ16 = new int[cVertCount * 3];
            cNormsQ14 = (nXyz != null) ? new short[cVertCount * 3] : null;
        }

        /* 4. Textured polygons */
        int totalT = numPolyT3 + numPolyT4;
        if (totalT > 0) {
            int maxTTri = numPolyT3 + numPolyT4 * 2;
            int[] rawTTriV = new int[maxTTri * 3];
            tTriPat = new int[maxTTri];
            tTriTex = new int[maxTTri];
            tTriBucket = new byte[maxTTri];
            int[] rawTUv = new int[maxTTri * 6];
            tTriCount = 0;
            tBucketMask = 0;
            if (pfmt == 3) {
                int matBits = r.ubits(8);
                int vidxBits = r.ubits(8);
                int uvBits = r.ubits(8);
                r.ubits(8);
                for (int i = 0; i < numPolyT3; i++) {
                    int mat = r.ubits(matBits);
                    byte bkt = encodeMatBucket(mat);
                    tBucketMask |= (1 << bkt);
                    int a = r.ubits(vidxBits), b = r.ubits(vidxBits), c = r.ubits(vidxBits);
                    int u0 = r.ubits(uvBits), v0 = r.ubits(uvBits);
                    int u1 = r.ubits(uvBits), v1 = r.ubits(uvBits);
                    int u2 = r.ubits(uvBits), v2 = r.ubits(uvBits);
                    if (a < nv && b < nv && c < nv) {
                        appendTexturedTri(rawTTriV, rawTUv, a, b, c, u0, v0, u1, v1, u2, v2,
                                polyTPat[i], polyTTex[i], true, bkt);
                    }
                }
                for (int i = 0; i < numPolyT4; i++) {
                    int mat = r.ubits(matBits);
                    byte bkt = encodeMatBucket(mat);
                    tBucketMask |= (1 << bkt);
                    int a = r.ubits(vidxBits), b = r.ubits(vidxBits), c = r.ubits(vidxBits), d = r.ubits(vidxBits);
                    int u0 = r.ubits(uvBits), v0 = r.ubits(uvBits);
                    int u1 = r.ubits(uvBits), v1 = r.ubits(uvBits);
                    int u2 = r.ubits(uvBits), v2 = r.ubits(uvBits);
                    int u3 = r.ubits(uvBits), v3 = r.ubits(uvBits);
                    int pat = polyTPat[numPolyT3 + i];
                    int texIdx = polyTTex[numPolyT3 + i];
                    if (a < nv && b < nv && c < nv && d < nv) {
                        appendTexturedTri(rawTTriV, rawTUv, a, b, c, u0, v0, u1, v1, u2, v2, pat, texIdx, true, bkt);
                        /* MBAC quads use Z-strip order (a,b,c,d): second tri is (b,d,c) */
                        appendTexturedTri(rawTTriV, rawTUv, b, d, c, u1, v1, u3, v3, u2, v2, pat, texIdx, true, bkt);
                    }
                }
            } else if (pfmt == 1) {
                for (int i = 0; i < numPolyT3; i++) {
                    int mat = r.u16();
                    byte bkt = encodeMatBucket(mat & 0x13);
                    tBucketMask |= (1 << bkt);
                    int a = r.u16(), b = r.u16(), c = r.u16();
                    int u0 = r.u8(), v0 = r.u8(), u1 = r.u8(), v1 = r.u8(), u2 = r.u8(), v2 = r.u8();
                    if (a < nv && b < nv && c < nv) {
                        appendTexturedTri(rawTTriV, rawTUv, a, b, c, u0, v0, u1, v1, u2, v2, 0, 0, false, bkt);
                    }
                }
                for (int i = 0; i < numPolyT4; i++) {
                    int mat = r.u16();
                    byte bkt = encodeMatBucket(mat & 0x13);
                    tBucketMask |= (1 << bkt);
                    int a = r.u16(), b = r.u16(), c = r.u16(), d = r.u16();
                    int u0 = r.u8(), v0 = r.u8(), u1 = r.u8(), v1 = r.u8(), u2 = r.u8(), v2 = r.u8(), u3 = r.u8(), v3 = r.u8();
                    if (a < nv && b < nv && c < nv && d < nv) {
                        appendTexturedTri(rawTTriV, rawTUv, a, b, c, u0, v0, u1, v1, u2, v2, 0, 0, false, bkt);
                        appendTexturedTri(rawTTriV, rawTUv, b, d, c, u1, v1, u3, v3, u2, v2, 0, 0, false, bkt);
                    }
                }
            }
            int rawTN = tTriCount * 3;
            tTriIdx = new short[rawTN];
            tIndicesU16 = new short[rawTN];
            if (rawTN > 0) {
                int cap = 16;
                while (cap < rawTN * 2) cap <<= 1;
                int mask = cap - 1;
                int[] ht = new int[cap];
                int[] tmpV = new int[rawTN];
                int[] tmpUv = new int[rawTN * 2];
                int uCnt = 0;
                for (int i = 0; i < rawTN; i++) {
                    int vi = rawTTriV[i];
                    int up = rawTUv[i * 2];
                    int vp = rawTUv[i * 2 + 1];
                    int h = (vi * 0x9E3779B1) ^ (up * 0x85EBCA6B) ^ vp;
                    h ^= (h >>> 16);
                    int slot = h & mask;
                    int found = -1;
                    while (true) {
                        int entry = ht[slot];
                        if (entry == 0) break;
                        int idx = entry - 1;
                        if (tmpV[idx] == vi && tmpUv[idx * 2] == up && tmpUv[idx * 2 + 1] == vp) {
                            found = idx;
                            break;
                        }
                        slot = (slot + 1) & mask;
                    }
                    if (found < 0) {
                        if (uCnt >= 65535) {
                            uCnt = -1;
                            break;
                        }
                        found = uCnt++;
                        tmpV[found] = vi;
                        tmpUv[found * 2] = up;
                        tmpUv[found * 2 + 1] = vp;
                        ht[slot] = found + 1;
                    }
                    tTriIdx[i] = (short) found;
                }
                if (uCnt > 0) {
                    tVertCount = uCnt;
                    tTriV = new int[uCnt];
                    tUvPx = new int[uCnt * 2];
                    System.arraycopy(tmpV, 0, tTriV, 0, uCnt);
                    System.arraycopy(tmpUv, 0, tUvPx, 0, uCnt * 2);
                } else {
                    tVertCount = rawTN;
                    tTriV = rawTTriV;
                    tUvPx = rawTUv;
                    for (int i = 0; i < rawTN; i++) tTriIdx[i] = (short) i;
                }
            } else {
                tVertCount = 0;
                tTriV = rawTTriV;
                tUvPx = rawTUv;
            }
            tPosQ16 = new int[tVertCount * 3];
            tNormsQ14 = (nXyz != null) ? new short[tVertCount * 3] : null;
        }
        r.clearCache();

        /* 5. Bones */
        wXyz = new int[nv * 3];
        if (nXyz != null) { wnXyz = new short[nv * 3]; }

        if (nb > 0 && r.pos + nb * 28 <= data.length) {
            boneSegVerts = new int[nb];
            boneParent = new int[nb];
            bindBoneMats412 = new int[nb * 12];
            worldBoneMats412 = new int[nb * 12];
            for (int b = 0; b < nb; b++) {
                boneSegVerts[b] = r.u16();
                boneParent[b] = r.s16();
                int off = b * 12;
                for (int m = 0; m < 12; m++) bindBoneMats412[off + m] = r.s16();
            }
            applyBonePose(null);
        } else {
            this.numBones = 0;
            applyBonePose(null);
        }
    }

    private void appendTexturedTri(
            int[] rawTTriV, int[] rawTUv,
            int a, int b, int c,
            int u0, int v0, int u1, int v1, int u2, int v2,
            int pat, int texIdx, boolean setPatTex, byte bkt) {
        int o = tTriCount * 3;
        int uo = tTriCount * 6;
        rawTTriV[o] = a; rawTTriV[o + 1] = b; rawTTriV[o + 2] = c;
        rawTUv[uo] = u0; rawTUv[uo + 1] = v0;
        rawTUv[uo + 2] = u1; rawTUv[uo + 3] = v1;
        rawTUv[uo + 4] = u2; rawTUv[uo + 5] = v2;
        if (setPatTex) {
            tTriPat[tTriCount] = pat;
            tTriTex[tTriCount] = texIdx;
        }
        tTriBucket[tTriCount] = bkt;
        tTriCount++;
    }

    private static final class BitReader {
        final byte[] data;
        int pos;
        int cache;
        int cached;

        BitReader(byte[] data) { this.data = data; }
        int u8() { return (pos < data.length) ? (data[pos++] & 0xFF) : 0; }
        int u16() { int lo = u8(); int hi = u8(); return lo | (hi << 8); }
        int s16() { return (short) u16(); }
        void clearCache() { cache = 0; cached = 0; }
        int ubits(int size) {
            if (size <= 0) return 0;
            while (size > cached) {
                cache |= (u8() << cached);
                cached += 8;
            }
            int mask = (size >= 32) ? -1 : ((1 << size) - 1);
            int res = cache & mask;
            cached -= size;
            cache >>>= size;
            return res;
        }
        int sbits(int size) {
            int lzb = 32 - size;
            return (ubits(size) << lzb) >> lzb;
        }
    }
}
