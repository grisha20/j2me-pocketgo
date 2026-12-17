package javax.microedition.m3g;

import jar2pocketgo.Native3DBridge;
import jar2pocketgo.NativeBridge;
import java.util.Hashtable;
import javax.microedition.lcdui.Graphics;
import org.teavm.interop.Address;

public final class Graphics3D {
    public static final int ANTIALIAS  = 2;
    public static final int DITHER     = 4;
    public static final int TRUE_COLOR = 8;
    public static final int OVERWRITE  = 16;

    private static final Graphics3D INSTANCE = new Graphics3D();
    private static final int[] IDENTITY_Q16 = new int[] {
        65536, 0, 0, 0,
        0, 65536, 0, 0,
        0, 0, 65536, 0,
        0, 0, 0, 65536
    };

    private Graphics boundTarget;
    private int targetHandle = -1;
    private int vpX, vpY, vpW = 240, vpH = 320;
    private int[] projQ16 = IDENTITY_Q16;
    private int[] viewQ16 = IDENTITY_Q16;
    private final Transform scratchProj = new Transform();
    private final Transform scratchView = new Transform();
    private final Transform scratchLocal = new Transform();
    private final Transform[] nodeStack = new Transform[32];
    private int nodeDepth;
    private int[] matColorBuf;
    private boolean depthClean;

    private boolean lightingActive;
    private int ambientR, ambientG, ambientB;
    private int dirR = 255, dirG = 255, dirB = 255;
    private int dirX_Q16 = 0, dirY_Q16 = 65536, dirZ_Q16 = 0;

    private Graphics3D() {}

    public static Graphics3D getInstance() {
        return INSTANCE;
    }

    public static Hashtable getProperties() {
        Hashtable props = new Hashtable();
        props.put("supportAntialiasing", Boolean.FALSE);
        props.put("supportTrueColor", Boolean.TRUE);
        props.put("supportDithering", Boolean.FALSE);
        props.put("supportMipmapping", Boolean.FALSE);
        props.put("supportPerspectiveCorrection", Boolean.TRUE);
        props.put("supportLocalCameraLighting", Boolean.FALSE);
        props.put("maxLights", Integer.valueOf(8));
        props.put("maxViewportWidth", Integer.valueOf(1024));
        props.put("maxViewportHeight", Integer.valueOf(1024));
        props.put("maxViewportDimension", Integer.valueOf(1024));
        props.put("maxTextureDimension", Integer.valueOf(512));
        props.put("maxSpriteCropDimension", Integer.valueOf(512));
        props.put("numTextureUnits", Integer.valueOf(1));
        return props;
    }

    public void bindTarget(Object target) {
        bindTarget(target, true, 0);
    }

    public void bindTarget(Object target, boolean depthBuffer, int hints) {
        if (!(target instanceof Graphics)) {
            throw new IllegalArgumentException();
        }
        this.boundTarget = (Graphics) target;
        int[] st = this.boundTarget.internalState();
        this.targetHandle = st[0];
        this.vpX = st[1] + st[3];
        this.vpY = st[2] + st[4];
        this.vpW = st[5] > 0 ? st[5] : 240;
        this.vpH = st[6] > 0 ? st[6] : 320;

        Native3DBridge.bindTarget(this.targetHandle, 0, depthBuffer ? 1 : 0, 0);
        this.depthClean = depthBuffer;
        Native3DBridge.setViewport(this.vpX, this.vpY, this.vpW, this.vpH);
    }

    public void releaseTarget() {
        this.boundTarget = null;
        this.targetHandle = -1;
        this.depthClean = false;
    }

    public Object getTarget() {
        return boundTarget;
    }

    public void setViewport(int x, int y, int width, int height) {
        if (width <= 0 || height <= 0) throw new IllegalArgumentException();
        int ox = 0, oy = 0;
        if (boundTarget != null) {
            int[] st = boundTarget.internalState();
            ox = st[1];
            oy = st[2];
        }
        this.vpX = ox + x;
        this.vpY = oy + y;
        this.vpW = width;
        this.vpH = height;
        Native3DBridge.setViewport(this.vpX, this.vpY, this.vpW, this.vpH);
    }

    public int getViewportX() { return vpX; }
    public int getViewportY() { return vpY; }
    public int getViewportWidth() { return vpW; }
    public int getViewportHeight() { return vpH; }

    public void clear(Background background) {
        if (targetHandle < 0) return;
        boolean clearColor = (background == null || background.isColorClearEnabled());
        boolean clearDepth = (background == null || background.isDepthClearEnabled());
        if (clearDepth && depthClean) clearDepth = false;
        int argb = (background != null) ? background.getColor() : 0xFF000000;
        Image2D bgImg = (clearColor && background != null) ? background.getImage() : null;
        int bgImgHandle = (bgImg != null) ? bgImg.internalHandle() : 0;
        if (clearColor && bgImgHandle > 0) {
            Native3DBridge.bindTarget(targetHandle, 0, clearDepth ? 1 : 0, argb);
            Native3DBridge.drawBackground(
                bgImgHandle, argb,
                background.getImageModeX(), background.getImageModeY(),
                background.getCropX(), background.getCropY(),
                background.getCropWidth(), background.getCropHeight()
            );
            if (clearDepth) depthClean = true;
        } else if (clearColor || clearDepth) {
            Native3DBridge.bindTarget(targetHandle, clearColor ? 1 : 0, clearDepth ? 1 : 0, argb);
            if (clearDepth) depthClean = true;
        }
    }

    public void setCamera(Camera camera, Transform transform) {
        if (camera == null) {
            projQ16 = IDENTITY_Q16;
            viewQ16 = IDENTITY_Q16;
            Native3DBridge.setCamera(Address.ofData(projQ16), Address.ofData(viewQ16));
            return;
        }
        projQ16 = camera.internalProjQ16();

        if (transform != null) {
            scratchView.set(transform);
            scratchView.invert();
            viewQ16 = scratchView.toQ16();
        } else {
            viewQ16 = IDENTITY_Q16;
        }
        Native3DBridge.setCamera(Address.ofData(projQ16), Address.ofData(viewQ16));
    }

    public void resetLights() {
        lightingActive = false;
        ambientR = ambientG = ambientB = 0;
        dirR = dirG = dirB = 0;
        dirX_Q16 = 0; dirY_Q16 = 65536; dirZ_Q16 = 0;
        Native3DBridge.setLight(0, 0, 0, 65536, 0, 0);
    }

    public int addLight(Light light, Transform transform) {
        if (light == null) throw new NullPointerException();
        lightingActive = true;
        float inten = light.getIntensity();
        if (inten < 0.0f) inten = 0.0f;
        int rgb = light.getColor();
        int r = clamp255((int) (((rgb >> 16) & 0xFF) * inten));
        int g = clamp255((int) (((rgb >> 8) & 0xFF) * inten));
        int b = clamp255((int) ((rgb & 0xFF) * inten));
        if (light.getMode() == Light.AMBIENT) {
            ambientR = clamp255(ambientR + r);
            ambientG = clamp255(ambientG + g);
            ambientB = clamp255(ambientB + b);
        } else if (r != 0 || g != 0 || b != 0) {
            dirR = clamp255(dirR + r);
            dirG = clamp255(dirG + g);
            dirB = clamp255(dirB + b);
            /* Default light forward is -Z in local frame -> direction toward light is +Z */
            if (transform != null) {
                float[] m = transform.internalRaw();
                float dx = m[8];
                float dy = m[9];
                float dz = m[10];
                double len = Math.sqrt(dx * dx + dy * dy + dz * dz);
                if (len > 1e-6) {
                    dirX_Q16 = (int) ((dx / len) * 65536.0);
                    dirY_Q16 = (int) ((dy / len) * 65536.0);
                    dirZ_Q16 = (int) ((dz / len) * 65536.0);
                }
            } else {
                dirX_Q16 = 0;
                dirY_Q16 = 0;
                dirZ_Q16 = 65536;
            }
        }
        int amb = (ambientR << 16) | (ambientG << 8) | ambientB;
        int dir = (dirR << 16) | (dirG << 8) | dirB;
        Native3DBridge.setLight(amb, dir, dirX_Q16, dirY_Q16, dirZ_Q16, 1);
        return 0;
    }

    public void render(World world) {
        if (world == null || targetHandle < 0) return;
        clear(world.getBackground());
        Camera cam = world.getActiveCamera();
        if (cam != null) {
            Transform camWorld = computeWorldTransform(cam, world);
            setCamera(cam, camWorld);
        }
        resetLights();
        Transform lightRoot = borrowNodeTransform();
        try {
            lightRoot.setIdentity();
            collectLights(world, world, lightRoot);
        } finally {
            nodeDepth--;
        }
        Transform rootXf = world.internalCompositeTransform();
        renderChildren(world, rootXf.isIdentity() ? null : rootXf);
    }

    private Transform borrowNodeTransform() {
        int d = nodeDepth++;
        if (d < nodeStack.length) {
            Transform t = nodeStack[d];
            if (t == null) {
                t = new Transform();
                nodeStack[d] = t;
            }
            return t;
        }
        return new Transform();
    }

    public void render(Node node, Transform transform) {
        if (node == null || !node.isRenderingEnabled() || targetHandle < 0) return;
        Transform loc = node.internalCompositeTransform();
        Transform acc;
        boolean borrowed = false;
        if (transform == null || transform.isIdentity()) {
            acc = loc;
        } else if (loc.isIdentity()) {
            acc = transform;
        } else {
            acc = borrowNodeTransform();
            borrowed = true;
            acc.set(transform);
            acc.postMultiply(loc);
        }
        try {
            if (node instanceof Mesh) {
                Mesh mesh = (Mesh) node;
                VertexBuffer vb = mesh.getVertexBuffer();
                int[] posOverride = null;
                short[] normOverride = null;
                if (mesh instanceof SkinnedMesh && vb != null) {
                    SkinnedMesh sm = (SkinnedMesh) mesh;
                    sm.updateSkin(lightingActive);
                    posOverride = sm.skinnedPositionsQ16();
                    if (lightingActive) {
                        normOverride = sm.skinnedNormalsQ14();
                    }
                } else if (vb != null) {
                    int[] bnd = vb.getLocalBoundsQ16();
                    if (bnd != null) {
                        int[] modelQ16 = (acc != null) ? acc.toQ16() : IDENTITY_Q16;
                        if (Native3DBridge.aabbVisible(Address.ofData(modelQ16), Address.ofData(bnd)) == 0) {
                            return;
                        }
                    }
                }
                int subCount = mesh.getSubmeshCount();
                for (int i = 0; i < subCount; i++) {
                    renderMeshSubmesh(vb, posOverride, normOverride, mesh.getIndexBuffer(i), mesh.getAppearance(i), acc, -1, posOverride == null);
                }
            } else if (node instanceof Sprite3D) {
                renderSprite3D((Sprite3D) node, acc);
            } else if (node instanceof Group) {
                renderChildren((Group) node, acc);
            }
        } finally {
            if (borrowed) nodeDepth--;
        }
    }

    private static final short[] SPRITE_QUAD_IDX = new short[] { 0, 1, 2, 0, 2, 3 };
    private static final int[] SPRITE_QUAD_POS = new int[] {
        -32768,  32768, 0,
        -32768, -32768, 0,
         32768, -32768, 0,
         32768,  32768, 0
    };
    private final int[] spriteUvBuf = new int[8];
    private final int[] spriteModelQ16 = new int[16];

    private void renderSprite3D(Sprite3D sp, Transform worldXf) {
        Image2D img = sp.getImage();
        if (img == null || targetHandle < 0) return;
        int texHandle = img.internalHandle();
        if (texHandle <= 0) return;

        int iw = img.getWidth();
        int ih = img.getHeight();
        if (iw <= 0 || ih <= 0) return;

        /* Billboard orientation: take world position from worldXf and camera right/up from viewQ16 transpose */
        int[] wm = worldXf.toQ16();
        long sx2 = (long) wm[0] * wm[0] + (long) wm[1] * wm[1] + (long) wm[2] * wm[2];
        long sy2 = (long) wm[4] * wm[4] + (long) wm[5] * wm[5] + (long) wm[6] * wm[6];
        int sx = isqrt64(sx2);
        int sy = isqrt64(sy2);
        if (sx <= 0) sx = 65536;
        if (sy <= 0) sy = 65536;

        spriteModelQ16[0]  = (int) (((long) viewQ16[0] * sx) >> 16);
        spriteModelQ16[1]  = (int) (((long) viewQ16[4] * sx) >> 16);
        spriteModelQ16[2]  = (int) (((long) viewQ16[8] * sx) >> 16);
        spriteModelQ16[3]  = 0;
        spriteModelQ16[4]  = (int) (((long) viewQ16[1] * sy) >> 16);
        spriteModelQ16[5]  = (int) (((long) viewQ16[5] * sy) >> 16);
        spriteModelQ16[6]  = (int) (((long) viewQ16[9] * sy) >> 16);
        spriteModelQ16[7]  = 0;
        spriteModelQ16[8]  = viewQ16[2];
        spriteModelQ16[9]  = viewQ16[6];
        spriteModelQ16[10] = viewQ16[10];
        spriteModelQ16[11] = 0;
        spriteModelQ16[12] = wm[12];
        spriteModelQ16[13] = wm[13];
        spriteModelQ16[14] = wm[14];
        spriteModelQ16[15] = 65536;

        int u0 = (sp.getCropX() << 16) / iw;
        int v0 = (sp.getCropY() << 16) / ih;
        int u1 = ((sp.getCropX() + sp.getCropWidth()) << 16) / iw;
        int v1 = ((sp.getCropY() + sp.getCropHeight()) << 16) / ih;
        spriteUvBuf[0] = u0; spriteUvBuf[1] = v0;
        spriteUvBuf[2] = u0; spriteUvBuf[3] = v1;
        spriteUvBuf[4] = u1; spriteUvBuf[5] = v1;
        spriteUvBuf[6] = u1; spriteUvBuf[7] = v0;

        int blendMode = 1; /* ALPHA */
        int zTest = 1;
        int zWrite = 0;
        Appearance app = sp.getAppearance();
        if (app != null && app.getCompositingMode() != null) {
            CompositingMode cm = app.getCompositingMode();
            zTest = cm.isDepthTestEnabled() ? 1 : 0;
            zWrite = cm.isDepthWriteEnabled() ? 1 : 0;
            int b = cm.getBlending();
            if (b == CompositingMode.ALPHA_ADD) blendMode = 3;
            else if (b == CompositingMode.REPLACE) blendMode = 0;
        }
        blendMode |= 0x300; /* WRAP_CLAMP S & T for 3D sprites */

        Native3DBridge.drawTriangles(
            Address.ofData(spriteModelQ16),
            Address.ofData(SPRITE_QUAD_POS), 4,
            Address.ofData(spriteUvBuf),
            Address.fromInt(0),
            Address.fromInt(0),
            Address.ofData(SPRITE_QUAD_IDX), 6,
            texHandle, blendMode, 2, zTest, zWrite
        );
    }

    private void renderChildren(Group group, Transform parentXf) {
        int count = group.getChildCount();
        for (int i = 0; i < count; i++) {
            Node child = group.getChild(i);
            if (child != null && child.isRenderingEnabled()) {
                render(child, parentXf);
            }
        }
    }

    public void render(VertexBuffer vertices, IndexBuffer triangles, Appearance appearance, Transform transform) {
        render(vertices, triangles, appearance, transform, -1);
    }

    public void render(VertexBuffer vertices, IndexBuffer triangles, Appearance appearance, Transform transform, int scope) {
        renderMeshSubmesh(vertices, null, null, triangles, appearance, transform, scope, false);
    }

    private void renderMeshSubmesh(VertexBuffer vertices, int[] posOverride, short[] normOverride,
                                   IndexBuffer triangles, Appearance appearance, Transform transform, int scope,
                                   boolean skipAabbTest) {
        if (targetHandle < 0 || vertices == null || triangles == null) return;

        int[] posQ16 = (posOverride != null) ? posOverride : vertices.flattenPositionsQ16();
        short[] idxU16 = triangles.internalTrianglesU16();
        int vCount = vertices.getVertexCount();
        if (posQ16 == null || idxU16 == null || vCount <= 0 || idxU16.length < 3) return;

        int[] modelQ16 = (transform != null) ? transform.toQ16() : IDENTITY_Q16;
        if (!skipAabbTest && posOverride == null) {
            int[] bnd = vertices.getLocalBoundsQ16();
            if (bnd != null && Native3DBridge.aabbVisible(Address.ofData(modelQ16), Address.ofData(bnd)) == 0) {
                return;
            }
        }

        int texHandle = 0;
        int blendMode = 0; /* REPLACE */
        int cullMode = 0;  /* CULL_BACK */
        int zTest = 1;
        int zWrite = 1;
        boolean needLighting = false;
        boolean ignoreVertexColors = false;
        int matDiffuseColor = 0xFFFFFFFF;
        short[] normsQ14 = null;

        if (appearance != null) {
            Texture2D tex = appearance.getTexture(0);
            int wrapFlags = 0;
            if (tex != null && tex.getImage() != null) {
                texHandle = tex.getImage().internalHandle();
                if (tex.getBlending() == Texture2D.FUNC_MODULATE) {
                    blendMode = 2; /* MODULATE */
                } else if (tex.getBlending() == Texture2D.FUNC_ADD) {
                    blendMode = 3;
                }
                if (tex.getWrappingS() == Texture2D.WRAP_CLAMP) wrapFlags |= 0x100;
                if (tex.getWrappingT() == Texture2D.WRAP_CLAMP) wrapFlags |= 0x200;
            }
            CompositingMode cm = appearance.getCompositingMode();
            if (cm != null) {
                zTest = cm.isDepthTestEnabled() ? 1 : 0;
                zWrite = cm.isDepthWriteEnabled() ? 1 : 0;
                int b = cm.getBlending();
                if (b == CompositingMode.ALPHA) blendMode = 1;
                else if (b == CompositingMode.ALPHA_ADD) blendMode = 3;
                else if (b == CompositingMode.MODULATE || b == CompositingMode.MODULATE_X2) blendMode = 2;
                else if (b == CompositingMode.REPLACE && cm.getAlphaThreshold() > 0.0f) blendMode = 1;
            }
            PolygonMode pm = appearance.getPolygonMode();
            if (pm != null) {
                int c = pm.getCulling();
                if (c == PolygonMode.CULL_NONE) cullMode = 2;
                else if (c == PolygonMode.CULL_FRONT) cullMode = (pm.getWinding() == PolygonMode.WINDING_CW) ? 0 : 1;
                else cullMode = (pm.getWinding() == PolygonMode.WINDING_CW) ? 1 : 0;
            }
            Material mat = appearance.getMaterial();
            if (mat != null) {
                if (!mat.isVertexColorTrackingEnabled()) {
                    ignoreVertexColors = true;
                    matDiffuseColor = mat.getColor(Material.DIFFUSE);
                }
                if (lightingActive) {
                    normsQ14 = (normOverride != null) ? normOverride : vertices.flattenNormalsQ14();
                    if (normsQ14 != null) {
                        needLighting = true;
                        if (blendMode != 1 && texHandle != 0 && texBlendAllowsModulate(appearance.getTexture(0))) {
                            blendMode = 2;
                        }
                    }
                }
            }
            blendMode |= wrapFlags;
        }

        int[] uvQ16 = (texHandle != 0) ? vertices.flattenUvQ16(0) : null;
        int[] colors;
        if (ignoreVertexColors) {
            if ((matDiffuseColor & 0x00FFFFFF) == 0x00FFFFFF) {
                colors = null;
            } else {
                if (matColorBuf == null || matColorBuf.length < vCount) {
                    matColorBuf = new int[vCount];
                }
                for (int i = 0; i < vCount; i++) {
                    matColorBuf[i] = matDiffuseColor;
                }
                colors = matColorBuf;
            }
        } else {
            colors = vertices.flattenColorsArgb();
        }
        if (!needLighting) {
            normsQ14 = null;
        }

        if (zWrite != 0) depthClean = false;
        Native3DBridge.drawTriangles(
            Address.ofData(modelQ16),
            Address.ofData(posQ16), vCount,
            uvQ16 != null ? Address.ofData(uvQ16) : Address.fromInt(0),
            colors != null ? Address.ofData(colors) : Address.fromInt(0),
            normsQ14 != null ? Address.ofData(normsQ14) : Address.fromInt(0),
            Address.ofData(idxU16), idxU16.length,
            texHandle, blendMode, cullMode, zTest, zWrite
        );
    }

    private static boolean texBlendAllowsModulate(Texture2D tex) {
        return tex != null && (tex.getBlending() == Texture2D.FUNC_MODULATE || tex.getBlending() == Texture2D.FUNC_BLEND);
    }

    private void collectLights(Node node, Node root, Transform acc) {
        if (!(node instanceof Light) && !(node instanceof Group)) return;
        scratchLocal.setIdentity();
        node.getCompositeTransform(scratchLocal);
        Transform cur = borrowNodeTransform();
        try {
            cur.set(acc);
            cur.postMultiply(scratchLocal);
            if (node instanceof Light) {
                addLight((Light) node, cur);
            } else {
                Group g = (Group) node;
                int count = g.getChildCount();
                for (int i = 0; i < count; i++) {
                    Node child = g.getChild(i);
                    if (child != null && (child instanceof Light || child instanceof Group)) {
                        collectLights(child, root, cur);
                    }
                }
            }
        } finally {
            nodeDepth--;
        }
    }

    private static Transform computeWorldTransform(Node node, Node stopParent) {
        if (node == null || node == stopParent) {
            Transform id = new Transform();
            if (stopParent != null) stopParent.getCompositeTransform(id);
            return id;
        }
        Transform parentXf = computeWorldTransform(node.getParent(), stopParent);
        Transform local = new Transform();
        node.getCompositeTransform(local);
        parentXf.postMultiply(local);
        return parentXf;
    }

    private static int clamp255(int v) {
        return v < 0 ? 0 : (v > 255 ? 255 : v);
    }

    private static int isqrt64(long v) {
        if (v <= 0L) return 0;
        long res = 0L;
        long bit = 1L << 60;
        while (bit > v) bit >>= 2;
        while (bit != 0L) {
            if (v >= res + bit) {
                v -= res + bit;
                res = (res >> 1) + bit;
            } else {
                res >>= 1;
            }
            bit >>= 2;
        }
        return (int) res;
    }
}
