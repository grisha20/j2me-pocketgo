package com.mascotcapsule.micro3d.v3;

import jar2pocketgo.Native3DBridge;
import javax.microedition.lcdui.Graphics;
import org.teavm.interop.Address;

public class Graphics3D {
    public static final int COMMAND_LIST_VERSION_1_0 = 0xFE000001;
    public static final int COMMAND_END              = 0x80000000;
    public static final int COMMAND_NOP              = 0x81000000;
    public static final int COMMAND_FLUSH            = 0x82000000;
    public static final int COMMAND_ATTRIBUTE        = 0x83000000;
    public static final int COMMAND_CLIP             = 0x84000000;
    public static final int COMMAND_CENTER           = 0x85000000;
    public static final int COMMAND_TEXTURE_INDEX    = 0x86000000;
    public static final int COMMAND_AFFINE_INDEX     = 0x87000000;
    public static final int COMMAND_PARALLEL_SCALE   = 0x90000000;
    public static final int COMMAND_PERSPECTIVE_FOV  = 0x92000000;
    public static final int COMMAND_THRESHOLD        = 0xAF000000;

    public static final int PRIMITIVE_POINTS         = 0x01000000;
    public static final int PRIMITIVE_LINES          = 0x02000000;
    public static final int PRIMITIVE_TRIANGLES      = 0x03000000;
    public static final int PRIMITIVE_QUADS          = 0x04000000;
    public static final int PRIMITIVE_POINT_SPRITES  = 0x05000000;

    public static final int PDATA_NONE               = 0x0000;
    public static final int PDATA_NORMAL_NONE        = 0x0000;
    public static final int PDATA_NORMAL_PER_FACE    = 0x0200;
    public static final int PDATA_NORMAL_PER_VERTEX  = 0x0300;
    public static final int PDATA_COLOR_NONE         = 0x0000;
    public static final int PDATA_COLOR_PER_COMMAND  = 0x0400;
    public static final int PDATA_COLOR_PER_FACE     = 0x0800;
    public static final int PDATA_COLOR_PER_VERTEX   = 0x0C00;
    public static final int PDATA_TEXURE_COORD_NONE  = 0x0000;
    public static final int PDATA_TEXURE_COORD       = 0x3000;

    public static final int PATTR_LIGHTING           = 0x01;
    public static final int PATTR_SPHERE_MAP         = 0x02;
    public static final int PATTR_COLORKEY           = 0x10;
    public static final int PATTR_BLEND_HALF         = 0x20;
    public static final int PATTR_BLEND_ADD          = 0x40;
    public static final int PATTR_BLEND_SUB          = 0x60;

    private Graphics bound;
    private int targetHandle = -1;
    private int vpW = 240, vpH = 320;

    public void bind(Graphics graphics) {
        if (graphics == null) throw new NullPointerException();
        this.bound = graphics;
        int[] st = graphics.internalState();
        this.targetHandle = st[0];
        this.vpW = st[5] > 0 ? st[5] : 240;
        this.vpH = st[6] > 0 ? st[6] : 320;
        Native3DBridge.bindTarget(this.targetHandle, 0, 1, 0xFF000000);
        Native3DBridge.setViewport(st[1] + st[3], st[2] + st[4], this.vpW, this.vpH);
    }

    public void release(Graphics graphics) {
        if (this.bound == graphics) {
            this.bound = null;
            this.targetHandle = -1;
        }
    }

    public void flush() {}
    public void dispose() { release(bound); }

    private final FigureLayout defaultLayout = new FigureLayout();

    public void drawFigure(Figure figure, int x, int y, FigureLayout layout, Effect3D effect) {
        renderFigure(figure, x, y, layout, effect);
    }

    public void renderFigure(Figure figure, int x, int y, FigureLayout layout, Effect3D effect) {
        if (targetHandle < 0 || figure == null) return;
        if (figure.cIdxCount <= 0 && figure.tIdxCount <= 0) return;

        FigureLayout fl = (layout != null) ? layout : defaultLayout;
        int[] proj = fl.toProjectionQ16(vpW, vpH, x, y);
        int[] view = fl.getAffineTrans().toViewQ16();
        Native3DBridge.setCamera(Address.ofData(proj), Address.ofData(view));

        boolean useLight = false;
        if (effect != null && effect.getLight() != null) {
            Light l = effect.getLight();
            int amb = scaleGray(l.getAmbIntensity());
            int dir = scaleGray(l.getDirIntensity());
            Vector3D d = l.getDirection();
            Native3DBridge.setLight(amb, dir, d.x << 4, d.y << 4, d.z << 4, 1);
            useLight = true;
        } else {
            Native3DBridge.setLight(0, 0, 0, 65536, 0, 0);
        }

        /* MBAC front faces are CW in right-handed space (screen cross > 0 -> MIDP_3D_CULL_FRONT=1).
           Flip if affine transform has negative determinant (mirror). */
        int singleCull = fl.getAffineTrans().hasNegativeDeterminant() ? 0 : 1;
        boolean allowSemi = (effect == null) || effect.isSemiTransparentEnabled();

        if (figure.cIdxCount > 0 && figure.cPosQ16 != null && figure.cIndicesU16 != null) {
            Address cColAddr = figure.cColorsArgb != null ? Address.ofData(figure.cColorsArgb) : Address.fromInt(0);
            Address cNormAddr = (useLight && figure.cNormsQ14 != null) ? Address.ofData(figure.cNormsQ14) : Address.fromInt(0);
            if (figure.cBucketMask == 1) {
                Native3DBridge.drawTriangles(
                    Address.fromInt(0),
                    Address.ofData(figure.cPosQ16), figure.cVertCount,
                    Address.fromInt(0), cColAddr, cNormAddr,
                    Address.ofData(figure.cIndicesU16), figure.cIdxCount,
                    0, 0, singleCull, 1, 1
                );
            } else {
                for (int bkt = 0; bkt < 10; bkt++) {
                    if ((figure.cBucketMask & (1 << bkt)) == 0) continue;
                    short[] idx = figure.getColoredIndicesForBucket(bkt);
                    if (idx == null || idx.length < 3) continue;
                    int cull = (bkt == 0 || bkt == 2) ? singleCull : 2;
                    int bm = 0;
                    int zw = 1;
                    if (bkt >= 4 && allowSemi) {
                        if (bkt <= 5) bm = 4;      /* HALF */
                        else if (bkt <= 7) bm = 3; /* ADD */
                        else bm = 5;               /* SUB */
                        zw = 0;
                    }
                    Native3DBridge.drawTriangles(
                        Address.fromInt(0),
                        Address.ofData(figure.cPosQ16), figure.cVertCount,
                        Address.fromInt(0), cColAddr, cNormAddr,
                        Address.ofData(idx), idx.length,
                        0, bm, cull, 1, zw
                    );
                }
            }
        }

        if (figure.tIdxCount > 0 && figure.tPosQ16 != null && figure.tIndicesU16 != null) {
            int litBlend = (useLight && figure.tNormsQ14 != null) ? 2 : 0;
            Address normAddr = (useLight && figure.tNormsQ14 != null) ? Address.ofData(figure.tNormsQ14) : Address.fromInt(0);
            if (figure.numTexSlots <= 1 && figure.tBucketMask == 1) {
                Texture tex = figure.getTexture();
                int texHandle = (tex != null) ? tex.internalOpaqueHandle() : 0;
                int[] uvQ16 = (tex != null) ? figure.getNormalizedUvQ16(tex.internalWidth(), tex.internalHeight()) : null;
                Native3DBridge.drawTriangles(
                    Address.fromInt(0),
                    Address.ofData(figure.tPosQ16), figure.tVertCount,
                    uvQ16 != null ? Address.ofData(uvQ16) : Address.fromInt(0),
                    Address.fromInt(0),
                    normAddr,
                    Address.ofData(figure.tIndicesU16), figure.tIdxCount,
                    texHandle, litBlend, singleCull, 1, 1
                );
            } else {
                int slots = Math.max(1, figure.numTexSlots);
                /* Pass 1: Opaque & colorkey (buckets 0..3) across all slots, then Pass 2: Semi-transparent (buckets 4..9) */
                for (int bkt = 0; bkt < 10; bkt++) {
                    if ((figure.tBucketMask & (1 << bkt)) == 0) continue;
                    boolean useColorkey = (bkt == 2 || bkt == 3 || bkt == 5 || bkt == 7 || bkt == 9);
                    int cull = (bkt == 0 || bkt == 2) ? singleCull : 2;
                    int bm = litBlend;
                    int zw = 1;
                    if (bkt >= 4 && allowSemi) {
                        if (bkt <= 5) bm = 4;      /* HALF */
                        else if (bkt <= 7) bm = 3; /* ADD */
                        else bm = 5;               /* SUB */
                        zw = 0;
                    }
                    for (int slot = 0; slot < slots; slot++) {
                        short[] idx = figure.getIndicesForTexBucket(slot, bkt);
                        if (idx == null || idx.length < 3) continue;
                        Texture tex = figure.getTextureAt(slot);
                        int texHandle = 0;
                        if (tex != null) {
                            texHandle = useColorkey ? tex.internalColorkeyHandle() : tex.internalOpaqueHandle();
                        }
                        int[] uvQ16 = (tex != null) ? figure.getNormalizedUvQ16(tex.internalWidth(), tex.internalHeight()) : null;
                        Address uvAddr = uvQ16 != null ? Address.ofData(uvQ16) : Address.fromInt(0);
                        Native3DBridge.drawTriangles(
                            Address.fromInt(0),
                            Address.ofData(figure.tPosQ16), figure.tVertCount,
                            uvAddr, Address.fromInt(0), (bkt >= 4) ? Address.fromInt(0) : normAddr,
                            Address.ofData(idx), idx.length,
                            texHandle, bm, cull, 1, zw
                        );
                    }
                }
            }
        }
    }

    public void drawCommandList(Texture[] textures, int x, int y, FigureLayout layout, Effect3D effect, int[] commandList) {
        if (targetHandle < 0 || commandList == null || commandList.length == 0) return;
        int pos = 0;
        if (commandList[0] == COMMAND_LIST_VERSION_1_0) pos = 1;
        int curTexIdx = 0;
        int curAttr = 0;
        FigureLayout fl = (layout != null) ? layout : defaultLayout;
        while (pos < commandList.length) {
            int cmd = commandList[pos++];
            int op = cmd & 0xFF000000;
            if (op == COMMAND_END) break;
            if (op == COMMAND_NOP || op == COMMAND_FLUSH) continue;
            if (op == COMMAND_ATTRIBUTE) { curAttr = cmd & 0xFF; continue; }
            if (op == COMMAND_TEXTURE_INDEX) { curTexIdx = cmd & 0xFF; continue; }
            if (op == COMMAND_AFFINE_INDEX) { fl.selectAffineTrans(cmd & 0xFF); continue; }
            if (op == COMMAND_CLIP) { pos += 4; continue; }
            if (op == COMMAND_CENTER) {
                if (pos + 1 < commandList.length) fl.setCenter(commandList[pos], commandList[pos + 1]);
                pos += 2;
                continue;
            }
            if (op == COMMAND_PARALLEL_SCALE) {
                if (pos + 1 < commandList.length) fl.setScale(commandList[pos], commandList[pos + 1]);
                pos += 2;
                continue;
            }
            if (op == COMMAND_PERSPECTIVE_FOV) {
                if (pos + 2 < commandList.length) fl.setPerspective(commandList[pos], commandList[pos + 1], commandList[pos + 2]);
                pos += 3;
                continue;
            }
            if (op == COMMAND_THRESHOLD) { pos += 3; continue; }
            if (op == PRIMITIVE_TRIANGLES || op == PRIMITIVE_QUADS) {
                int numPrims = (cmd >> 16) & 0xFF;
                int vpp = (op == PRIMITIVE_QUADS) ? 4 : 3;
                int nVerts = numPrims * vpp;
                int vLen = nVerts * 3;
                if (pos + vLen > commandList.length) break;
                int[] verts = new int[vLen];
                System.arraycopy(commandList, pos, verts, 0, vLen);
                pos += vLen;

                int nMode = cmd & 0x0300;
                if (nMode == PDATA_NORMAL_PER_FACE) pos += numPrims * 3;
                else if (nMode == PDATA_NORMAL_PER_VERTEX) pos += nVerts * 3;

                int[] uvs = null;
                if ((cmd & PDATA_TEXURE_COORD) != 0) {
                    int uLen = nVerts * 2;
                    if (pos + uLen <= commandList.length) {
                        uvs = new int[uLen];
                        System.arraycopy(commandList, pos, uvs, 0, uLen);
                    }
                    pos += uLen;
                }

                int[] cols = null;
                int cMode = cmd & 0x0C00;
                int cLen = (cMode == PDATA_COLOR_PER_COMMAND) ? 1
                         : (cMode == PDATA_COLOR_PER_FACE) ? numPrims
                         : (cMode == PDATA_COLOR_PER_VERTEX) ? nVerts : 0;
                if (cLen > 0) {
                    if (pos + cLen <= commandList.length) {
                        cols = new int[cLen];
                        System.arraycopy(commandList, pos, cols, 0, cLen);
                    }
                    pos += cLen;
                }
                Texture tex = (textures != null && curTexIdx >= 0 && curTexIdx < textures.length) ? textures[curTexIdx] : null;
                renderPrimitives(tex, x, y, fl, effect, cmd | curAttr, numPrims, verts, null, uvs, cols);
            } else {
                break;
            }
        }
    }

    public void renderPrimitives(Texture texture, int x, int y, FigureLayout layout, Effect3D effect,
                                 int command, int numPrimitives,
                                 int[] vertexCoords, int[] normals, int[] textureCoords, int[] colors) {
        if (targetHandle < 0 || numPrimitives <= 0 || vertexCoords == null) return;

        int primType = command & 0xFF000000;
        if (primType != PRIMITIVE_TRIANGLES && primType != PRIMITIVE_QUADS) return;

        int vertsPerPrim = (primType == PRIMITIVE_QUADS) ? 4 : 3;
        int vCount = Math.min(numPrimitives * vertsPerPrim, vertexCoords.length / 3);
        if (vCount <= 0) return;

        int[] posQ16 = new int[vCount * 3];
        for (int i = 0; i < vCount * 3; i++) {
            posQ16[i] = vertexCoords[i] << 16;
        }

        int[] uvQ16 = null;
        if ((command & PDATA_TEXURE_COORD) != 0 && textureCoords != null) {
            int tw = (texture != null && texture.internalWidth() > 0) ? texture.internalWidth() : 256;
            int th = (texture != null && texture.internalHeight() > 0) ? texture.internalHeight() : 256;
            uvQ16 = new int[vCount * 2];
            for (int i = 0; i < vCount && i * 2 + 1 < textureCoords.length; i++) {
                uvQ16[i * 2]     = (textureCoords[i * 2] << 16) / tw;
                uvQ16[i * 2 + 1] = (textureCoords[i * 2 + 1] << 16) / th;
            }
        }

        int[] colArgb = new int[vCount];
        int colMode = command & 0x0C00;
        for (int p = 0; p < numPrimitives; p++) {
            for (int v = 0; v < vertsPerPrim; v++) {
                int vi = p * vertsPerPrim + v;
                if (vi >= vCount) break;
                int c = 0xFFFFFFFF;
                if (colMode == PDATA_COLOR_PER_COMMAND && colors != null && colors.length > 0) c = 0xFF000000 | colors[0];
                else if (colMode == PDATA_COLOR_PER_FACE && colors != null && p < colors.length) c = 0xFF000000 | colors[p];
                else if (colMode == PDATA_COLOR_PER_VERTEX && colors != null && vi < colors.length) c = 0xFF000000 | colors[vi];
                colArgb[vi] = c;
            }
        }

        int triPrims = (primType == PRIMITIVE_QUADS) ? (numPrimitives * 2) : numPrimitives;
        short[] idx = new short[triPrims * 3];
        int o = 0;
        for (int p = 0; p < numPrimitives; p++) {
            int b = p * vertsPerPrim;
            if (b + 2 >= vCount) break;
            if (vertsPerPrim == 3) {
                idx[o++] = (short) b;
                idx[o++] = (short) (b + 1);
                idx[o++] = (short) (b + 2);
            } else if (b + 3 < vCount) {
                idx[o++] = (short) b;
                idx[o++] = (short) (b + 1);
                idx[o++] = (short) (b + 2);
                idx[o++] = (short) b;
                idx[o++] = (short) (b + 2);
                idx[o++] = (short) (b + 3);
            }
        }

        FigureLayout fl = (layout != null) ? layout : defaultLayout;
        int[] proj = fl.toProjectionQ16(vpW, vpH, x, y);
        int[] view = fl.getAffineTrans().toViewQ16();
        Native3DBridge.setCamera(Address.ofData(proj), Address.ofData(view));

        if (effect != null && (command & PATTR_LIGHTING) != 0 && effect.getLight() != null) {
            Light l = effect.getLight();
            int amb = scaleGray(l.getAmbIntensity());
            int dir = scaleGray(l.getDirIntensity());
            Vector3D d = l.getDirection();
            Native3DBridge.setLight(amb, dir, d.x << 4, d.y << 4, d.z << 4, 1);
        } else {
            Native3DBridge.setLight(0, 0, 0, 65536, 0, 0);
        }

        int blendMode = 0;
        boolean allowBlend = (effect == null) || effect.isSemiTransparentEnabled();
        if (allowBlend) {
            int blendBits = command & 0x60;
            if (blendBits == PATTR_BLEND_HALF) blendMode = 4;
            else if (blendBits == PATTR_BLEND_ADD) blendMode = 3;
            else if (blendBits == PATTR_BLEND_SUB) blendMode = 5;
        }
        boolean wantColorkey = ((command & PATTR_COLORKEY) != 0);
        int texHandle = 0;
        if (texture != null) {
            texHandle = wantColorkey ? texture.internalColorkeyHandle() : texture.internalOpaqueHandle();
        }
        int zTest = fl.isPerspective() ? 1 : 0;
        int zWrite = (zTest != 0 && blendMode != 3 && blendMode != 4 && blendMode != 5) ? 1 : 0;

        Native3DBridge.drawTriangles(
            Address.fromInt(0),
            Address.ofData(posQ16), vCount,
            uvQ16 != null ? Address.ofData(uvQ16) : Address.fromInt(0),
            Address.ofData(colArgb),
            Address.fromInt(0),
            Address.ofData(idx), o,
            texHandle, blendMode, 2, zTest, zWrite
        );
    }

    private static int scaleGray(int intensity4096) {
        int c = (intensity4096 * 255) >> 12;
        if (c < 0) c = 0;
        if (c > 255) c = 255;
        return (c << 16) | (c << 8) | c;
    }
}
