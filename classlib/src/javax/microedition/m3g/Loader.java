package javax.microedition.m3g;

import jar2pocketgo.NativeBridge;
import java.io.ByteArrayOutputStream;
import java.io.InputStream;
import java.util.Vector;
import javax.microedition.lcdui.Image;
import org.teavm.interop.Address;

public final class Loader {
    private static final byte[] M3G_MAGIC = new byte[] {
        (byte) 0xAB, 'J', 'S', 'R', '1', '8', '4', (byte) 0xBB, 0x0D, 0x0A, 0x1A, 0x0A
    };

    private Loader() {}

    public static Object3D[] load(byte[] data, int offset) {
        if (data == null || offset < 0 || offset >= data.length) {
            throw new IllegalArgumentException();
        }
        int rem = data.length - offset;

        /* 1. PNG texture passed directly through M3G Loader.load(...) */
        if (rem >= 8
                && (data[offset] & 0xFF) == 0x89
                && data[offset + 1] == 'P'
                && data[offset + 2] == 'N'
                && data[offset + 3] == 'G') {
            Image img = Image.createImage(data, offset, rem);
            if (img != null) {
                return new Object3D[] { new Image2D(Image2D.RGBA, img) };
            }
            return new Object3D[0];
        }

        /* 2. JSR-184 binary .m3g scene file */
        if (rem >= 12 && matchMagic(data, offset)) {
            return parseM3g(data, offset, data.length);
        }

        NativeBridge.logOnce(500, "M3G Loader: unrecognized binary header");
        return new Object3D[0];
    }

    public static Object3D[] load(String name) {
        if (name == null) throw new NullPointerException();
        byte[] raw = jar2pocketgo.PakResources.readAllBytes(name.startsWith("/") ? name : "/" + name);
        if (raw == null) {
            raw = jar2pocketgo.PakResources.readAllBytes(name);
        }
        if (raw == null || raw.length == 0) {
            NativeBridge.logOnce(501, "M3G Loader resource not found: " + name);
            return new Object3D[0];
        }
        return load(raw, 0);
    }

    private static boolean matchMagic(byte[] d, int off) {
        for (int i = 0; i < 12; i++) {
            if (d[off + i] != M3G_MAGIC[i]) return false;
        }
        return true;
    }

    private static Object3D[] parseM3g(byte[] data, int offset, int end) {
        Vector objs = new Vector();
        Vector refs = new Vector();
        objs.addElement(null); /* 1-based JSR-184 object indices */
        refs.addElement(Boolean.TRUE);

        int pos = offset + 12;
        while (pos + 13 <= end) {
            int comp = data[pos++] & 0xFF;
            int totalLen = readS32LE(data, pos); pos += 4;
            int uncompLen = readS32LE(data, pos); pos += 4;
            int bodyLen = totalLen - 13;
            if (bodyLen < 0 || pos + bodyLen + 4 > end) break;

            byte[] section;
            int secOff;
            int secEnd;
            if (comp == 0) {
                section = data;
                secOff = pos;
                secEnd = pos + bodyLen;
            } else if (comp == 1) {
                if (uncompLen <= 0 || uncompLen > 4 * 1024 * 1024) break;
                byte[] compSlice = new byte[bodyLen];
                System.arraycopy(data, pos, compSlice, 0, bodyLen);
                section = new byte[uncompLen];
                int got = NativeBridge.cZlibInflate(
                    Address.ofData(compSlice), bodyLen,
                    Address.ofData(section), uncompLen);
                if (got <= 0) {
                    NativeBridge.logOnce(502, "M3G Loader: zlib inflate failed");
                    break;
                }
                secOff = 0;
                secEnd = got;
            } else {
                NativeBridge.logOnce(503, "M3G Loader: unsupported section compression " + comp);
                break;
            }
            pos += bodyLen + 4; /* skip body + adler32 */

            Reader r = new Reader(section, secOff, secEnd, objs, refs);
            while (r.pos + 5 <= r.end) {
                int otype = r.u8();
                int olen = r.s32();
                int objStart = r.pos;
                int objEnd = objStart + olen;
                if (olen < 0 || objEnd > r.end) break;

                if (otype == 0) {
                    /* JSR-184 spec: Header object occupies index 1 in the object index table */
                    r.pos = objEnd;
                    objs.addElement(null);
                    refs.addElement(Boolean.TRUE);
                    continue;
                }

                Object3D obj = r.readObject(otype, objEnd);
                r.pos = objEnd;
                objs.addElement(obj);
                refs.addElement(Boolean.FALSE);
            }
        }

        /* Collect unreferenced root objects in file order */
        int rootCount = 0;
        for (int i = 1; i < objs.size(); i++) {
            if (objs.elementAt(i) != null && !((Boolean) refs.elementAt(i)).booleanValue()) {
                rootCount++;
            }
        }
        Object3D[] roots = new Object3D[rootCount];
        int k = 0;
        for (int i = 1; i < objs.size(); i++) {
            Object3D o = (Object3D) objs.elementAt(i);
            if (o != null && !((Boolean) refs.elementAt(i)).booleanValue()) {
                roots[k++] = o;
            }
        }
        return roots;
    }

    private static int readS32LE(byte[] b, int p) {
        return (b[p] & 0xFF)
             | ((b[p + 1] & 0xFF) << 8)
             | ((b[p + 2] & 0xFF) << 16)
             | ((b[p + 3] & 0xFF) << 24);
    }

    private static final class Reader {
        final byte[] buf;
        int pos;
        final int end;
        final Vector objs;
        final Vector refs;

        Reader(byte[] buf, int pos, int end, Vector objs, Vector refs) {
            this.buf = buf;
            this.pos = pos;
            this.end = end;
            this.objs = objs;
            this.refs = refs;
        }

        int u8() { return buf[pos++] & 0xFF; }
        byte s8() { return buf[pos++]; }
        boolean bool() { return buf[pos++] != 0; }
        int u16() {
            int v = (buf[pos] & 0xFF) | ((buf[pos + 1] & 0xFF) << 8);
            pos += 2;
            return v;
        }
        short s16() { return (short) u16(); }
        int s32() {
            int v = (buf[pos] & 0xFF)
                  | ((buf[pos + 1] & 0xFF) << 8)
                  | ((buf[pos + 2] & 0xFF) << 16)
                  | ((buf[pos + 3] & 0xFF) << 24);
            pos += 4;
            return v;
        }
        float f32() { return Float.intBitsToFloat(s32()); }

        int colorRGB() {
            int r = u8(), g = u8(), b = u8();
            return (r << 16) | (g << 8) | b;
        }

        int colorRGBA() {
            int r = u8(), g = u8(), b = u8(), a = u8();
            return (a << 24) | (r << 16) | (g << 8) | b;
        }

        Object3D ref(int idx) {
            if (idx <= 0 || idx >= objs.size()) return null;
            refs.setElementAt(Boolean.TRUE, idx);
            return (Object3D) objs.elementAt(idx);
        }

        /* Common Object3D header fields (stored temporarily, applied once object is created) */
        int tmpUserID;
        int[] tmpTracks;

        void readObject3DHeader() {
            tmpUserID = s32();
            int nt = s32();
            if (nt > 0) {
                tmpTracks = new int[nt];
                for (int i = 0; i < nt; i++) tmpTracks[i] = s32();
            } else {
                tmpTracks = null;
            }
            int np = s32();
            for (int i = 0; i < np; i++) {
                s32(); /* parameterID */
                int plen = s32();
                pos += plen;
            }
        }

        void applyObject3DHeader(Object3D o) {
            if (o == null) return;
            o.setUserID(tmpUserID);
            if (tmpTracks != null) {
                for (int i = 0; i < tmpTracks.length; i++) {
                    Object3D t = ref(tmpTracks[i]);
                    if (t instanceof AnimationTrack) {
                        o.addAnimationTrack((AnimationTrack) t);
                    }
                }
            }
        }

        boolean tmpHasComp, tmpHasGen;
        float tmpTx, tmpTy, tmpTz, tmpSx, tmpSy, tmpSz, tmpAng, tmpAx, tmpAy, tmpAz;
        float[] tmpMat;

        void readTransformableHeader() {
            readObject3DHeader();
            tmpHasComp = bool();
            if (tmpHasComp) {
                tmpTx = f32(); tmpTy = f32(); tmpTz = f32();
                tmpSx = f32(); tmpSy = f32(); tmpSz = f32();
                tmpAng = f32(); tmpAx = f32(); tmpAy = f32(); tmpAz = f32();
            }
            tmpHasGen = bool();
            if (tmpHasGen) {
                if (tmpMat == null) tmpMat = new float[16];
                for (int i = 0; i < 16; i++) tmpMat[i] = f32();
            }
        }

        void applyTransformableHeader(Transformable t) {
            applyObject3DHeader(t);
            if (t == null) return;
            if (tmpHasComp) {
                t.setTranslation(tmpTx, tmpTy, tmpTz);
                t.setScale(tmpSx, tmpSy, tmpSz);
                t.setOrientation(tmpAng, tmpAx, tmpAy, tmpAz);
            }
            if (tmpHasGen) {
                Transform xf = new Transform();
                xf.set(tmpMat);
                t.setTransform(xf);
            }
        }

        boolean tmpRendEn;

        void readNodeHeader() {
            readTransformableHeader();
            tmpRendEn = bool();
            bool(); /* enablePicking */
            u8();   /* alphaFactor */
            s32();  /* scope */
            if (bool()) { /* hasAlignment */
                u8(); u8(); s32(); s32();
            }
        }

        void applyNodeHeader(Node n) {
            applyTransformableHeader(n);
            if (n != null) n.setRenderingEnable(tmpRendEn);
        }

        Object3D readObject(int otype, int objEnd) {
            switch (otype) {
                case 1: return readAnimationController();
                case 2: return readAnimationTrack();
                case 3: return readAppearance();
                case 4: return readBackground();
                case 5: return readCamera();
                case 6: return readCompositingMode();
                case 7: return readFog();
                case 8: return readPolygonMode();
                case 9: return readGroup();
                case 10: return readImage2D();
                case 11: return readTriangleStripArray();
                case 12: return readLight();
                case 13: return readMaterial();
                case 14: return readMesh();
                case 15: return readMorphingMesh();
                case 16: return readSkinnedMesh();
                case 17: return readTexture2D();
                case 18: return readSprite3D();
                case 19: return readKeyframeSequence();
                case 20: return readVertexArray();
                case 21: return readVertexBuffer();
                case 22: return readWorld();
                case 255: return readExternalReference(objEnd);
                default:
                    pos = objEnd;
                    return null;
            }
        }

        private Object3D readExternalReference(int objEnd) {
            int start = pos;
            int endStr = start;
            while (endStr < objEnd && buf[endStr] != 0) endStr++;
            pos = objEnd;
            String uri = new String(buf, start, endStr - start);
            if (uri.length() > 0) {
                Object3D[] ext = Loader.load(uri);
                if (ext != null && ext.length > 0 && ext[0] != null) {
                    return ext[0];
                }
            }
            return new Image2D(Image2D.RGBA, 1, 1);
        }

        private AnimationController readAnimationController() {
            readObject3DHeader();
            AnimationController ac = new AnimationController();
            applyObject3DHeader(ac);
            float speed = f32();
            float weight = f32();
            int start = s32();
            int endInt = s32();
            float refSeq = f32();
            int refWorld = s32();
            ac.setWeight(weight >= 0.0f ? weight : 1.0f);
            ac.setActiveInterval(start, endInt);
            ac.setPosition(refSeq, refWorld);
            ac.setSpeed(speed, refWorld);
            return ac;
        }

        private AnimationTrack readAnimationTrack() {
            readObject3DHeader();
            int seqIdx = s32();
            int ctrlIdx = s32();
            int prop = s32();
            Object3D seqObj = ref(seqIdx);
            Object3D ctrlObj = ref(ctrlIdx);
            if (!(seqObj instanceof KeyframeSequence)) return null;
            AnimationTrack tr = new AnimationTrack((KeyframeSequence) seqObj, prop);
            if (ctrlObj instanceof AnimationController) {
                tr.setController((AnimationController) ctrlObj);
            }
            applyObject3DHeader(tr);
            return tr;
        }

        private Appearance readAppearance() {
            readObject3DHeader();
            Appearance app = new Appearance();
            applyObject3DHeader(app);
            app.setLayer(s8());
            Object3D cm = ref(s32());
            Object3D fg = ref(s32());
            Object3D pm = ref(s32());
            Object3D mt = ref(s32());
            if (cm instanceof CompositingMode) app.setCompositingMode((CompositingMode) cm);
            if (fg instanceof Fog) app.setFog((Fog) fg);
            if (pm instanceof PolygonMode) app.setPolygonMode((PolygonMode) pm);
            if (mt instanceof Material) app.setMaterial((Material) mt);
            int ntex = s32();
            for (int i = 0; i < ntex; i++) {
                Object3D tx = ref(s32());
                if (i < 4 && tx instanceof Texture2D) {
                    app.setTexture(i, (Texture2D) tx);
                }
            }
            return app;
        }

        private Background readBackground() {
            readObject3DHeader();
            Background bg = new Background();
            applyObject3DHeader(bg);
            bg.setColor(colorRGBA());
            ref(s32()); /* backgroundImage */
            u8(); u8(); /* imageModeX, imageModeY */
            s32(); s32(); s32(); s32(); /* cropX, Y, W, H */
            bg.setDepthClearEnable(bool());
            bg.setColorClearEnable(bool());
            return bg;
        }

        private Camera readCamera() {
            readNodeHeader();
            Camera cam = new Camera();
            applyNodeHeader(cam);
            int ptype = u8();
            if (ptype == Camera.GENERIC) {
                float[] m = new float[16];
                for (int i = 0; i < 16; i++) m[i] = f32();
                Transform xf = new Transform();
                xf.set(m);
                cam.setGeneric(xf);
            } else {
                float fovy = f32();
                float aspect = f32();
                float near = f32();
                float far = f32();
                if (ptype == Camera.PARALLEL) cam.setParallel(fovy, aspect, near, far);
                else cam.setPerspective(fovy, aspect, near, far);
            }
            return cam;
        }

        private CompositingMode readCompositingMode() {
            readObject3DHeader();
            CompositingMode cm = new CompositingMode();
            applyObject3DHeader(cm);
            cm.setDepthTestEnable(bool());
            cm.setDepthWriteEnable(bool());
            cm.setColorWriteEnable(bool());
            cm.setAlphaWriteEnable(bool());
            cm.setBlending(u8());
            cm.setAlphaThreshold((float) u8() / 255.0f);
            float factor = f32();
            float units = f32();
            cm.setDepthOffset(factor, units);
            return cm;
        }

        private Fog readFog() {
            readObject3DHeader();
            Fog fg = new Fog();
            applyObject3DHeader(fg);
            fg.setColor(colorRGB());
            int mode = u8();
            fg.setMode(mode);
            if (mode == Fog.EXPONENTIAL) {
                fg.setDensity(f32());
            } else {
                float near = f32();
                float far = f32();
                fg.setLinear(near, far);
            }
            return fg;
        }

        private PolygonMode readPolygonMode() {
            readObject3DHeader();
            PolygonMode pm = new PolygonMode();
            applyObject3DHeader(pm);
            pm.setCulling(u8());
            pm.setShading(u8());
            pm.setWinding(u8());
            pm.setTwoSidedLightingEnable(bool());
            pm.setLocalCameraLightingEnable(bool());
            pm.setPerspectiveCorrectionEnable(bool());
            return pm;
        }

        private Group readGroup() {
            readNodeHeader();
            Group g = new Group();
            applyNodeHeader(g);
            int nc = s32();
            for (int i = 0; i < nc; i++) {
                Object3D c = ref(s32());
                if (c instanceof Node) g.addChild((Node) c);
            }
            return g;
        }

        private Image2D readImage2D() {
            readObject3DHeader();
            int fmt = u8();
            boolean isMutable = bool();
            int w = s32();
            int h = s32();
            Image2D img;
            if (isMutable) {
                img = new Image2D(fmt, w, h);
            } else {
                int plen = s32();
                byte[] pal = null;
                if (plen > 0) {
                    pal = new byte[plen];
                    System.arraycopy(buf, pos, pal, 0, plen);
                    pos += plen;
                }
                int pixLen = s32();
                byte[] pix = new byte[pixLen];
                if (pixLen > 0) {
                    System.arraycopy(buf, pos, pix, 0, pixLen);
                    pos += pixLen;
                }
                img = new Image2D(fmt, w, h, pix, pal);
            }
            applyObject3DHeader(img);
            return img;
        }

        private TriangleStripArray readTriangleStripArray() {
            readObject3DHeader();
            int enc = u8();
            int startIndex = 0;
            int[] indices = null;
            if (enc == 0) {
                startIndex = s32();
            } else if (enc == 1) {
                startIndex = u8();
            } else if (enc == 2) {
                startIndex = u16();
            } else if (enc == 128) {
                int n = s32();
                indices = new int[n];
                for (int i = 0; i < n; i++) indices[i] = s32();
            } else if (enc == 129) {
                int n = s32();
                indices = new int[n];
                for (int i = 0; i < n; i++) indices[i] = u8();
            } else if (enc == 130) {
                int n = s32();
                indices = new int[n];
                for (int i = 0; i < n; i++) indices[i] = u16();
            }
            int ns = s32();
            int[] stripLengths = new int[ns];
            for (int i = 0; i < ns; i++) stripLengths[i] = s32();
            TriangleStripArray tsa = (indices != null)
                ? new TriangleStripArray(indices, stripLengths)
                : new TriangleStripArray(startIndex, stripLengths);
            applyObject3DHeader(tsa);
            return tsa;
        }

        private Light readLight() {
            readNodeHeader();
            Light lt = new Light();
            applyNodeHeader(lt);
            f32(); f32(); f32(); /* attenuation constant/linear/quadratic */
            lt.setColor(colorRGB());
            lt.setMode(u8());
            lt.setIntensity(f32());
            f32(); f32(); /* spotAngle, spotExponent */
            return lt;
        }

        private Material readMaterial() {
            readObject3DHeader();
            Material mt = new Material();
            applyObject3DHeader(mt);
            mt.setColor(Material.AMBIENT, colorRGB());
            mt.setColor(Material.DIFFUSE, colorRGBA());
            mt.setColor(Material.EMISSIVE, colorRGB());
            mt.setColor(Material.SPECULAR, colorRGB());
            mt.setShininess(f32());
            mt.setVertexColorTrackingEnable(bool());
            return mt;
        }

        private Mesh readMesh() {
            readNodeHeader();
            Object3D vbObj = ref(s32());
            int nsub = s32();
            IndexBuffer[] ibs = new IndexBuffer[nsub];
            Appearance[] apps = new Appearance[nsub];
            for (int i = 0; i < nsub; i++) {
                Object3D ib = ref(s32());
                Object3D ap = ref(s32());
                if (ib instanceof IndexBuffer) ibs[i] = (IndexBuffer) ib;
                if (ap instanceof Appearance) apps[i] = (Appearance) ap;
            }
            if (!(vbObj instanceof VertexBuffer) || nsub <= 0) return null;
            Mesh mesh = new Mesh((VertexBuffer) vbObj, ibs, apps);
            applyNodeHeader(mesh);
            return mesh;
        }

        private Mesh readMorphingMesh() {
            Mesh base = readMesh();
            int nTargets = s32();
            for (int i = 0; i < nTargets; i++) {
                ref(s32()); /* morphTarget VertexBuffer */
                f32();      /* initialWeight */
            }
            return base;
        }

        private SkinnedMesh readSkinnedMesh() {
            readNodeHeader();
            Object3D vbObj = ref(s32());
            int nsub = s32();
            IndexBuffer[] ibs = new IndexBuffer[nsub];
            Appearance[] apps = new Appearance[nsub];
            for (int i = 0; i < nsub; i++) {
                Object3D ib = ref(s32());
                Object3D ap = ref(s32());
                if (ib instanceof IndexBuffer) ibs[i] = (IndexBuffer) ib;
                if (ap instanceof Appearance) apps[i] = (Appearance) ap;
            }
            Object3D skelObj = ref(s32());
            Group skeleton = (skelObj instanceof Group) ? (Group) skelObj : new Group();
            SkinnedMesh sm = (vbObj instanceof VertexBuffer && nsub > 0)
                ? new SkinnedMesh((VertexBuffer) vbObj, ibs, apps, skeleton)
                : null;
            if (sm != null) applyNodeHeader(sm);
            int trCount = s32();
            for (int i = 0; i < trCount; i++) {
                Object3D bone = ref(s32());
                int firstV = s32();
                int numV = s32();
                int weight = s32();
                if (sm != null && bone instanceof Node && weight > 0 && numV > 0 && firstV >= 0) {
                    sm.addTransform((Node) bone, weight, firstV, numV);
                }
            }
            return sm;
        }

        private Sprite3D readSprite3D() {
            readNodeHeader();
            Object3D imgObj = ref(s32());
            Object3D appObj = ref(s32());
            boolean isScaled = bool();
            int cx = s32(), cy = s32(), cw = s32(), ch = s32();
            Image2D img = (imgObj instanceof Image2D) ? (Image2D) imgObj : new Image2D(Image2D.RGBA, 1, 1);
            Appearance app = (appObj instanceof Appearance) ? (Appearance) appObj : null;
            Sprite3D sp = new Sprite3D(isScaled, img, app);
            sp.setCrop(cx, cy, cw, ch);
            applyNodeHeader(sp);
            return sp;
        }

        private Texture2D readTexture2D() {
            readTransformableHeader();
            Object3D imgObj = ref(s32());
            int blendCol = colorRGB();
            int blendFunc = u8();
            int wrapS = u8();
            int wrapT = u8();
            int levelF = u8();
            int imgF = u8();
            Image2D img = (imgObj instanceof Image2D) ? (Image2D) imgObj : new Image2D(Image2D.RGB, 1, 1);
            Texture2D tex = new Texture2D(img);
            tex.setBlendColor(blendCol);
            tex.setBlending(blendFunc);
            tex.setWrapping(wrapS, wrapT);
            tex.setFiltering(levelF, imgF);
            applyTransformableHeader(tex);
            return tex;
        }

        private KeyframeSequence readKeyframeSequence() {
            readObject3DHeader();
            int interp = u8();
            int rep = u8();
            int enc = u8();
            int dur = s32();
            int r0 = s32();
            int r1 = s32();
            int ncomp = s32();
            int nkf = s32();
            KeyframeSequence ks = new KeyframeSequence(nkf, ncomp, interp);
            applyObject3DHeader(ks);
            if (dur > 0) ks.setDuration(dur);
            if (rep == KeyframeSequence.CONSTANT || rep == KeyframeSequence.LOOP) {
                ks.setRepeatMode(rep);
            }
            float[] val = new float[ncomp];
            if (enc == 0) {
                for (int i = 0; i < nkf; i++) {
                    int t = s32();
                    for (int c = 0; c < ncomp; c++) val[c] = f32();
                    ks.setKeyframe(i, t >= 0 ? t : 0, val);
                }
            } else if (enc == 1 || enc == 2) {
                float[] bias = new float[ncomp];
                float[] range = new float[ncomp];
                for (int c = 0; c < ncomp; c++) bias[c] = f32();
                for (int c = 0; c < ncomp; c++) range[c] = f32();
                float invMax = (enc == 1) ? (1.0f / 255.0f) : (1.0f / 65535.0f);
                for (int i = 0; i < nkf; i++) {
                    int t = s32();
                    for (int c = 0; c < ncomp; c++) {
                        int q = (enc == 1) ? u8() : u16();
                        val[c] = bias[c] + (float) q * invMax * range[c];
                    }
                    ks.setKeyframe(i, t >= 0 ? t : 0, val);
                }
            }
            if (r0 >= 0 && r0 < nkf && r1 >= 0 && r1 < nkf) {
                ks.setValidRange(r0, r1);
            }
            return ks;
        }

        private VertexArray readVertexArray() {
            readObject3DHeader();
            int csize = u8();
            int ccnt = u8();
            int enc = u8();
            int vcnt = u16();
            VertexArray va = new VertexArray(vcnt, ccnt, csize);
            applyObject3DHeader(va);
            int total = vcnt * ccnt;
            if (csize == 1) {
                byte[] dst = va.internalBytes();
                if (enc == 0) {
                    System.arraycopy(buf, pos, dst, 0, total);
                    pos += total;
                } else {
                    int[] acc = new int[ccnt];
                    for (int v = 0; v < vcnt; v++) {
                        int base = v * ccnt;
                        for (int c = 0; c < ccnt; c++) {
                            acc[c] = (byte) (acc[c] + s8());
                            dst[base + c] = (byte) acc[c];
                        }
                    }
                }
            } else {
                short[] dst = va.internalShorts();
                if (enc == 0) {
                    for (int i = 0; i < total; i++) dst[i] = s16();
                } else {
                    int[] acc = new int[ccnt];
                    for (int v = 0; v < vcnt; v++) {
                        int base = v * ccnt;
                        for (int c = 0; c < ccnt; c++) {
                            acc[c] = (short) (acc[c] + s16());
                            dst[base + c] = (short) acc[c];
                        }
                    }
                }
            }
            return va;
        }

        private VertexBuffer readVertexBuffer() {
            readObject3DHeader();
            VertexBuffer vb = new VertexBuffer();
            applyObject3DHeader(vb);
            vb.setDefaultColor(colorRGBA());

            Object3D posArr = ref(s32());
            float[] bias = new float[3];
            bias[0] = f32(); bias[1] = f32(); bias[2] = f32();
            float scale = f32();
            if (posArr instanceof VertexArray) {
                vb.setPositions((VertexArray) posArr, scale, bias);
            }

            Object3D normArr = ref(s32());
            if (normArr instanceof VertexArray) vb.setNormals((VertexArray) normArr);

            Object3D colArr = ref(s32());
            if (colArr instanceof VertexArray) vb.setColors((VertexArray) colArr);

            int ntc = s32();
            for (int i = 0; i < ntc; i++) {
                Object3D tcArr = ref(s32());
                bias[0] = f32(); bias[1] = f32(); bias[2] = f32();
                float tcScale = f32();
                if (i < 4 && tcArr instanceof VertexArray) {
                    vb.setTexCoords(i, (VertexArray) tcArr, tcScale, bias);
                }
            }
            return vb;
        }

        private World readWorld() {
            readNodeHeader();
            World w = new World();
            applyNodeHeader(w);
            int nc = s32();
            for (int i = 0; i < nc; i++) {
                Object3D c = ref(s32());
                if (c instanceof Node) w.addChild((Node) c);
            }
            Object3D cam = ref(s32());
            Object3D bg = ref(s32());
            if (cam instanceof Camera) w.setActiveCamera((Camera) cam);
            if (bg instanceof Background) w.setBackground((Background) bg);
            return w;
        }
    }
}
