package javax.microedition.m3g;

import jar2pocketgo.Native3DBridge;
import java.util.Vector;
import org.teavm.interop.Address;

public class SkinnedMesh extends Mesh {
    private final Group skeleton;
    private final Vector boneSlots = new Vector();
    private final Vector bindings = new Vector();

    private final Node[] bonePathScratch = new Node[32];
    private final Transform scratchCur = new Transform();

    private boolean skinCompiled = false;
    private boolean hasSkin = false;
    private int compiledVCount = -1;
    private BoneSlot[] boneArray;
    private int[] boneMatsQ16;
    private int[] vtxStart;
    private byte[] vtxLen;
    private short[] entryBone;
    private int[] entryWeightQ16;
    private int[] skinnedPosQ16;
    private short[] skinnedNormQ14;

    private int skelNodeCount = 0;
    private Node[] skelNodes;
    private Node[] skelExpectedParent;
    private int[] skelParentIdx;
    private Transform[] skelWorld;
    private int[] boneToSkelIdx;

    private static final class BoneSlot {
        final Node bone;
        final Transform restInv = new Transform();

        BoneSlot(Node bone) {
            this.bone = bone;
        }
    }

    private static final class BoneBinding {
        final int boneIdx;
        final Node bone;
        final int weight;
        final int firstVertex;
        final int numVertices;

        BoneBinding(int boneIdx, Node bone, int weight, int firstVertex, int numVertices) {
            this.boneIdx = boneIdx;
            this.bone = bone;
            this.weight = weight;
            this.firstVertex = firstVertex;
            this.numVertices = numVertices;
        }
    }

    public SkinnedMesh(VertexBuffer vertices, IndexBuffer submesh, Appearance appearance, Group skeleton) {
        super(vertices, submesh, appearance);
        if (skeleton == null) throw new NullPointerException();
        this.skeleton = skeleton;
        this.skeleton.setParent(this);
    }

    public SkinnedMesh(VertexBuffer vertices, IndexBuffer[] submeshes, Appearance[] appearances, Group skeleton) {
        super(vertices, submeshes, appearances);
        if (skeleton == null) throw new NullPointerException();
        this.skeleton = skeleton;
        this.skeleton.setParent(this);
    }

    public Group getSkeleton() {
        return skeleton;
    }

    private void computeBoneToMeshTransform(Node bone, Transform out) {
        int depth = 0;
        Node cur = bone;
        while (cur != null && cur != this && depth < bonePathScratch.length) {
            bonePathScratch[depth++] = cur;
            if (cur == skeleton) break;
            cur = cur.getParent();
        }
        out.setIdentity();
        for (int i = depth - 1; i >= 0; i--) {
            out.postMultiply(bonePathScratch[i].internalCompositeTransform());
        }
    }

    public void addTransform(Node bone, int weight, int firstVertex, int numVertices) {
        if (bone == null) throw new NullPointerException();
        if (weight <= 0 || numVertices <= 0 || firstVertex < 0) throw new IllegalArgumentException();
        int boneIdx = -1;
        for (int i = 0; i < boneSlots.size(); i++) {
            if (((BoneSlot) boneSlots.elementAt(i)).bone == bone) {
                boneIdx = i;
                break;
            }
        }
        if (boneIdx < 0) {
            BoneSlot slot = new BoneSlot(bone);
            computeBoneToMeshTransform(bone, slot.restInv);
            slot.restInv.invert();
            boneIdx = boneSlots.size();
            boneSlots.addElement(slot);
        }
        bindings.addElement(new BoneBinding(boneIdx, bone, weight, firstVertex, numVertices));
        skinCompiled = false;
    }

    public void getBoneTransform(Node bone, Transform transform) {
        if (bone == null || transform == null) throw new NullPointerException();
        computeBoneToMeshTransform(bone, transform);
    }

    public int getBoneVertices(Node bone, int[] indices, float[] weights) {
        if (bone == null) throw new NullPointerException();
        int total = 0;
        for (int i = 0; i < bindings.size(); i++) {
            BoneBinding b = (BoneBinding) bindings.elementAt(i);
            if (b.bone == bone) {
                for (int v = 0; v < b.numVertices; v++) {
                    if (indices != null && total < indices.length) indices[total] = b.firstVertex + v;
                    if (weights != null && total < weights.length) weights[total] = (float) b.weight;
                    total++;
                }
            }
        }
        return total;
    }

    public int animate(int time) {
        super.animate(time);
        if (skeleton != null) skeleton.animate(time);
        return 0;
    }

    private void compileSkin(int vCount, int[] restPosQ16) {
        skinCompiled = true;
        compiledVCount = vCount;
        int nb = bindings.size();
        if (nb == 0 || vCount <= 0 || restPosQ16 == null) {
            hasSkin = false;
            skinnedPosQ16 = restPosQ16;
            return;
        }

        int[] counts = new int[vCount];
        long[] sumW = new long[vCount];
        int totalEntries = 0;
        for (int i = 0; i < nb; i++) {
            BoneBinding b = (BoneBinding) bindings.elementAt(i);
            int start = b.firstVertex;
            int end = start + b.numVertices;
            if (end > vCount) end = vCount;
            for (int v = start; v < end; v++) {
                counts[v]++;
                sumW[v] += b.weight;
                totalEntries++;
            }
        }
        if (totalEntries == 0) {
            hasSkin = false;
            skinnedPosQ16 = restPosQ16;
            return;
        }

        hasSkin = true;
        int slotCount = boneSlots.size();
        boneArray = new BoneSlot[slotCount];
        for (int i = 0; i < slotCount; i++) boneArray[i] = (BoneSlot) boneSlots.elementAt(i);
        boneMatsQ16 = new int[slotCount * 12];
        buildSkelCache();

        vtxStart = new int[vCount];
        vtxLen = new byte[vCount];
        int[] vtxFill = new int[vCount];
        int off = 0;
        for (int v = 0; v < vCount; v++) {
            vtxStart[v] = off;
            vtxFill[v] = off;
            int c = counts[v];
            vtxLen[v] = (byte) (c > 127 ? 127 : c);
            off += c;
        }

        entryBone = new short[totalEntries];
        entryWeightQ16 = new int[totalEntries];
        int[] rawWeights = new int[totalEntries];
        for (int i = 0; i < nb; i++) {
            BoneBinding b = (BoneBinding) bindings.elementAt(i);
            int start = b.firstVertex;
            int end = start + b.numVertices;
            if (end > vCount) end = vCount;
            for (int v = start; v < end; v++) {
                int pos = vtxFill[v]++;
                entryBone[pos] = (short) b.boneIdx;
                rawWeights[pos] = b.weight;
            }
        }

        for (int v = 0; v < vCount; v++) {
            int c = counts[v];
            if (c <= 0) continue;
            int st = vtxStart[v];
            if (c == 1) {
                entryWeightQ16[st] = 65536;
            } else {
                long total = sumW[v];
                int acc = 0;
                for (int k = 0; k < c - 1; k++) {
                    int wq = (total > 0) ? (int) (((long) rawWeights[st + k] << 16) / total) : (65536 / c);
                    entryWeightQ16[st + k] = wq;
                    acc += wq;
                }
                entryWeightQ16[st + c - 1] = 65536 - acc;
            }
        }

        skinnedPosQ16 = new int[vCount * 3];
        System.arraycopy(restPosQ16, 0, skinnedPosQ16, 0, Math.min(restPosQ16.length, skinnedPosQ16.length));
    }

    private void buildSkelCache() {
        int slotCount = (boneArray != null) ? boneArray.length : 0;
        skelNodeCount = 0;
        if (slotCount <= 0) {
            boneToSkelIdx = null;
            return;
        }
        int cap = Math.max(16, slotCount * 2);
        Node[] nodes = new Node[cap];
        Node[] expParents = new Node[cap];
        int[] pIdx = new int[cap];
        int[] bToS = new int[slotCount];
        int cnt = 0;

        for (int i = 0; i < slotCount; i++) {
            bToS[i] = -1;
            int depth = 0;
            Node cur = boneArray[i].bone;
            while (cur != null && cur != this && depth < bonePathScratch.length) {
                bonePathScratch[depth++] = cur;
                if (cur == skeleton) break;
                cur = cur.getParent();
            }
            int prevIdx = -1;
            for (int j = depth - 1; j >= 0; j--) {
                Node n = bonePathScratch[j];
                int found = -1;
                for (int k = 0; k < cnt; k++) {
                    if (nodes[k] == n) {
                        found = k;
                        break;
                    }
                }
                if (found < 0) {
                    if (cnt >= cap) {
                        int ncap = cap * 2;
                        Node[] nn = new Node[ncap];
                        Node[] nep = new Node[ncap];
                        int[] npi = new int[ncap];
                        System.arraycopy(nodes, 0, nn, 0, cnt);
                        System.arraycopy(expParents, 0, nep, 0, cnt);
                        System.arraycopy(pIdx, 0, npi, 0, cnt);
                        nodes = nn; expParents = nep; pIdx = npi;
                        cap = ncap;
                    }
                    found = cnt++;
                    nodes[found] = n;
                    expParents[found] = n.getParent();
                    pIdx[found] = prevIdx;
                }
                prevIdx = found;
            }
            bToS[i] = prevIdx;
        }

        skelNodeCount = cnt;
        skelNodes = nodes;
        skelExpectedParent = expParents;
        skelParentIdx = pIdx;
        boneToSkelIdx = bToS;
        skelWorld = new Transform[cnt];
        for (int i = 0; i < cnt; i++) {
            skelWorld[i] = new Transform();
        }
    }

    public void updateSkin(boolean needNormals) {
        VertexBuffer vb = getVertexBuffer();
        if (vb == null) {
            skinnedPosQ16 = null;
            skinnedNormQ14 = null;
            return;
        }
        int[] restPosQ16 = vb.flattenPositionsQ16();
        int vCount = vb.getVertexCount();
        if (!skinCompiled || compiledVCount != vCount) {
            compileSkin(vCount, restPosQ16);
        }
        if (!hasSkin || restPosQ16 == null) {
            skinnedPosQ16 = restPosQ16;
            skinnedNormQ14 = needNormals ? vb.flattenNormalsQ14() : null;
            return;
        }

        boolean cacheOk = (skelNodeCount > 0);
        if (cacheOk) {
            for (int k = 0; k < skelNodeCount; k++) {
                if (skelParentIdx[k] >= 0 && skelNodes[k].getParent() != skelExpectedParent[k]) {
                    cacheOk = false;
                    break;
                }
            }
        }
        if (cacheOk) {
            for (int k = 0; k < skelNodeCount; k++) {
                Transform loc = skelNodes[k].internalCompositeTransform();
                int pIdx = skelParentIdx[k];
                Transform w = skelWorld[k];
                if (pIdx < 0) {
                    w.set(loc);
                } else {
                    Transform pw = skelWorld[pIdx];
                    if (pw.isIdentity()) {
                        w.set(loc);
                    } else if (loc.isIdentity()) {
                        w.set(pw);
                    } else {
                        w.set(pw);
                        w.postMultiply(loc);
                    }
                }
            }
        }

        int[] mats = boneMatsQ16;
        for (int i = 0; i < boneArray.length; i++) {
            BoneSlot bs = boneArray[i];
            int si = (cacheOk && boneToSkelIdx != null) ? boneToSkelIdx[i] : -1;
            if (si >= 0) {
                scratchCur.set(skelWorld[si]);
            } else {
                computeBoneToMeshTransform(bs.bone, scratchCur);
            }
            scratchCur.postMultiply(bs.restInv);
            float[] sm = scratchCur.internalRaw();
            int off = i * 12;
            mats[off]      = Transform.floatToQ16(sm[0]);
            mats[off + 1]  = Transform.floatToQ16(sm[4]);
            mats[off + 2]  = Transform.floatToQ16(sm[8]);
            mats[off + 3]  = Transform.floatToQ16(sm[12]);
            mats[off + 4]  = Transform.floatToQ16(sm[1]);
            mats[off + 5]  = Transform.floatToQ16(sm[5]);
            mats[off + 6]  = Transform.floatToQ16(sm[9]);
            mats[off + 7]  = Transform.floatToQ16(sm[13]);
            mats[off + 8]  = Transform.floatToQ16(sm[2]);
            mats[off + 9]  = Transform.floatToQ16(sm[6]);
            mats[off + 10] = Transform.floatToQ16(sm[10]);
            mats[off + 11] = Transform.floatToQ16(sm[14]);
        }

        short[] restNorm = null;
        if (needNormals) {
            restNorm = vb.flattenNormalsQ14();
            if (restNorm != null) {
                if (skinnedNormQ14 == null || skinnedNormQ14.length < restNorm.length) {
                    skinnedNormQ14 = new short[restNorm.length];
                    System.arraycopy(restNorm, 0, skinnedNormQ14, 0, restNorm.length);
                }
            } else {
                skinnedNormQ14 = null;
            }
        }

        Native3DBridge.m3gSkin(
            Address.ofData(mats),
            boneArray.length,
            Address.ofData(restPosQ16),
            (needNormals && restNorm != null) ? Address.ofData(restNorm) : Address.fromInt(0),
            Address.ofData(vtxStart),
            Address.ofData(vtxLen),
            Address.ofData(entryBone),
            Address.ofData(entryWeightQ16),
            vCount,
            Address.ofData(skinnedPosQ16),
            (needNormals && skinnedNormQ14 != null) ? Address.ofData(skinnedNormQ14) : Address.fromInt(0));
    }

    public int[] skinnedPositionsQ16() {
        return skinnedPosQ16;
    }

    public short[] skinnedNormalsQ14() {
        return skinnedNormQ14;
    }
}
