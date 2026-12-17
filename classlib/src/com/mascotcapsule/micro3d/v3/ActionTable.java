package com.mascotcapsule.micro3d.v3;

import jar2pocketgo.Native3DBridge;
import jar2pocketgo.PakResources;
import org.teavm.interop.Address;

public class ActionTable {
    private ActionData[] actions = new ActionData[0];
    private int numBones;

    public ActionTable(byte[] b) {
        if (b != null) parseMtra(b);
    }

    public ActionTable(String name) {
        if (name != null) {
            byte[] data = PakResources.readAllBytes(name);
            if (data == null && !name.startsWith("/")) data = PakResources.readAllBytes("/" + name);
            if (data != null) parseMtra(data);
        }
    }

    public int getNumActions() {
        return actions.length;
    }

    public int getNumFrames(int idx) {
        if (idx < 0 || idx >= actions.length) return 0;
        return actions[idx].keyframes << 16;
    }

    public int getNumFrame(int idx) {
        return getNumFrames(idx);
    }

    public int internalNumBones() {
        return numBones;
    }

    public void dispose() {}

    int getDynamicPattern(int actionIdx, int frameQ16) {
        if (actionIdx < 0 || actionIdx >= actions.length) return -1;
        ActionData act = actions[actionIdx];
        if (act.dynFrames == null || act.dynFrames.length == 0) return -1;
        int f = frameQ16 >> 16;
        int pat = -1;
        for (int i = 0; i < act.dynFrames.length; i++) {
            if (act.dynFrames[i] <= f) pat = act.dynPatterns[i];
            else break;
        }
        return pat;
    }

    boolean evaluateFrame(int actionIdx, int frameQ16, int[] outMats412) {
        if (actionIdx < 0 || actionIdx >= actions.length || outMats412 == null) return false;
        ActionData act = actions[actionIdx];
        int nb = Math.min(numBones, outMats412.length / 12);
        if (nb <= 0) return true;
        Address tdAddr = (act.trackData != null && act.trackData.length > 0)
            ? Address.ofData(act.trackData)
            : Address.fromInt(0);
        Native3DBridge.mascotEvalAction(
            nb,
            frameQ16,
            Address.ofData(act.boneDesc),
            tdAddr,
            Address.ofData(outMats412));
        return true;
    }

    private void parseMtra(byte[] d) {
        if (d.length < 28 || d[0] != 'M' || d[1] != 'T') return;
        int ver = d[2] & 0xFF;
        if (d[3] != 0 || ver < 2 || ver > 5) return;
        MtraReader r = new MtraReader(d);
        r.pos = 4;
        int nAct = r.u16();
        int nBones = r.u16();
        if (nAct <= 0 || nAct > 1024 || nBones <= 0 || nBones > 1024) return;
        this.numBones = nBones;
        for (int i = 0; i < 8; i++) r.u16(); /* transTypeCounts */
        r.s32(); /* dataSize */

        ActionData[] list = new ActionData[nAct];
        ShortBuf sb = new ShortBuf(nBones * 16);
        for (int a = 0; a < nAct; a++) {
            int kfs = r.u16();
            sb.size = 0;
            ActionData ad = new ActionData(kfs, nBones);
            for (int b = 0; b < nBones; b++) {
                readBoneAction(r, ad.boneDesc, b, sb);
            }
            ad.trackData = sb.toArray();
            if (ver >= 5) {
                int dc = r.u16();
                if (dc > 0) {
                    ad.dynFrames = new int[dc];
                    ad.dynPatterns = new int[dc];
                    for (int j = 0; j < dc; j++) {
                        ad.dynFrames[j] = r.u16();
                        ad.dynPatterns[j] = r.s32();
                    }
                }
            }
            list[a] = ad;
        }
        this.actions = list;
    }

    private static void readBoneAction(MtraReader r, int[] boneDesc, int b, ShortBuf sb) {
        int base = b * 10;
        int type = r.u8();
        boneDesc[base] = type;
        boneDesc[base + 1] = -1;
        switch (type) {
            case 0:
                boneDesc[base + 1] = sb.size;
                for (int i = 0; i < 12; i++) sb.add(r.s16());
                break;
            case 1:
                break;
            case 2:
                readVec3Track(r, sb, boneDesc, base + 2); /* trans */
                readVec3Track(r, sb, boneDesc, base + 4); /* scale */
                readVec3Track(r, sb, boneDesc, base + 6); /* rot */
                readRollTrack(r, sb, boneDesc, base + 8); /* roll */
                break;
            case 3:
                boneDesc[base + 2] = sb.size;
                boneDesc[base + 3] = 1;
                sb.add(0);
                sb.add(r.s16());
                sb.add(r.s16());
                sb.add(r.s16());
                readVec3Track(r, sb, boneDesc, base + 6); /* rot */
                boneDesc[base + 8] = sb.size;
                boneDesc[base + 9] = 1;
                sb.add(0);
                sb.add(r.s16());
                break;
            case 4:
                readVec3Track(r, sb, boneDesc, base + 6); /* rot */
                readRollTrack(r, sb, boneDesc, base + 8); /* roll */
                break;
            case 5:
                readVec3Track(r, sb, boneDesc, base + 6); /* rot */
                break;
            case 6:
                readVec3Track(r, sb, boneDesc, base + 2); /* trans */
                readVec3Track(r, sb, boneDesc, base + 6); /* rot */
                readRollTrack(r, sb, boneDesc, base + 8); /* roll */
                break;
            default:
                boneDesc[base] = 1;
                break;
        }
    }

    private static void readVec3Track(MtraReader r, ShortBuf sb, int[] boneDesc, int slot) {
        int count = r.u16();
        boneDesc[slot] = sb.size;
        boneDesc[slot + 1] = count;
        for (int i = 0; i < count; i++) {
            sb.add(r.u16());
            sb.add(r.s16());
            sb.add(r.s16());
            sb.add(r.s16());
        }
    }

    private static void readRollTrack(MtraReader r, ShortBuf sb, int[] boneDesc, int slot) {
        int count = r.u16();
        boneDesc[slot] = sb.size;
        boneDesc[slot + 1] = count;
        for (int i = 0; i < count; i++) {
            sb.add(r.u16());
            sb.add(r.s16());
        }
    }

    private static final class MtraReader {
        final byte[] d;
        int pos;
        MtraReader(byte[] d) { this.d = d; }
        int u8() { return (pos < d.length) ? (d[pos++] & 0xFF) : 0; }
        int u16() { int lo = u8(); int hi = u8(); return lo | (hi << 8); }
        int s16() { return (short) u16(); }
        int s32() { int b0 = u8(), b1 = u8(), b2 = u8(), b3 = u8(); return b0 | (b1 << 8) | (b2 << 16) | (b3 << 24); }
    }

    private static final class ShortBuf {
        short[] data;
        int size;
        ShortBuf(int cap) {
            this.data = new short[cap > 16 ? cap : 16];
        }
        void add(int v) {
            if (size >= data.length) {
                short[] n = new short[data.length * 2];
                System.arraycopy(data, 0, n, 0, data.length);
                data = n;
            }
            data[size++] = (short) v;
        }
        short[] toArray() {
            if (size == 0) return null;
            short[] out = new short[size];
            System.arraycopy(data, 0, out, 0, size);
            return out;
        }
    }

    private static final class ActionData {
        final int keyframes;
        final int[] boneDesc;
        short[] trackData;
        int[] dynFrames;
        int[] dynPatterns;
        ActionData(int keyframes, int numBones) {
            this.keyframes = keyframes;
            this.boneDesc = new int[numBones * 10];
        }
    }
}
