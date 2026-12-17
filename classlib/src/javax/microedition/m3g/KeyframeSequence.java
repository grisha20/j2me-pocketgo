package javax.microedition.m3g;

public class KeyframeSequence extends Object3D {
    public static final int LINEAR   = 176;
    public static final int SLERP    = 177;
    public static final int SPLINE   = 178;
    public static final int SQUAD    = 179;
    public static final int STEP     = 180;
    public static final int CONSTANT = 192;
    public static final int LOOP     = 193;

    private final int interpolationType;
    private final int keyframeCount;
    private final int componentCount;
    private final int[] times;
    private final float[][] keyframes;
    private int repeatMode = CONSTANT;
    private int duration;
    private int validFirst;
    private int validLast;

    public KeyframeSequence(int numKeyframes, int numComponents, int interpolation) {
        if (numKeyframes <= 0 || numComponents <= 0) throw new IllegalArgumentException();
        this.keyframeCount = numKeyframes;
        this.componentCount = numComponents;
        this.interpolationType = interpolation;
        this.times = new int[numKeyframes];
        this.keyframes = new float[numKeyframes][numComponents];
        this.validFirst = 0;
        this.validLast = numKeyframes - 1;
    }

    public void setKeyframe(int index, int time, float[] value) {
        if (index < 0 || index >= keyframeCount || value == null || value.length < componentCount || time < 0) {
            throw new IllegalArgumentException();
        }
        times[index] = time;
        System.arraycopy(value, 0, keyframes[index], 0, componentCount);
    }

    public int getKeyframe(int index, float[] value) {
        if (index < 0 || index >= keyframeCount) throw new IndexOutOfBoundsException();
        if (value != null) {
            if (value.length < componentCount) throw new IllegalArgumentException();
            System.arraycopy(keyframes[index], 0, value, 0, componentCount);
        }
        return times[index];
    }

    public void setDuration(int duration) {
        if (duration <= 0) throw new IllegalArgumentException();
        this.duration = duration;
    }

    public int getDuration() { return duration; }

    public void setRepeatMode(int mode) {
        if (mode != CONSTANT && mode != LOOP) throw new IllegalArgumentException();
        this.repeatMode = mode;
    }

    public int getRepeatMode() { return repeatMode; }

    public void setValidRange(int first, int last) {
        if (first < 0 || first >= keyframeCount || last < 0 || last >= keyframeCount) {
            throw new IndexOutOfBoundsException();
        }
        this.validFirst = first;
        this.validLast = last;
    }

    public int getValidRangeFirst() { return validFirst; }
    public int getValidRangeLast() { return validLast; }
    public int getKeyframeCount() { return keyframeCount; }
    public int getComponentCount() { return componentCount; }
    public int getInterpolationType() { return interpolationType; }

    public boolean sample(int worldTime, AnimationController ctrl, float[] out) {
        if (keyframeCount <= 0 || out == null || out.length < componentCount) return false;
        float seqTime;
        if (ctrl != null) {
            if (ctrl.getWeight() <= 0.0f) return false;
            int s = ctrl.getActiveIntervalStart();
            int e = ctrl.getActiveIntervalEnd();
            if (e > s && (worldTime < s || worldTime >= e)) return false;
            seqTime = ctrl.getPosition(worldTime);
        } else {
            seqTime = (float) worldTime;
        }
        if (repeatMode == LOOP && duration > 0) {
            seqTime = seqTime % (float) duration;
            if (seqTime < 0.0f) seqTime += (float) duration;
        }
        int first = validFirst;
        int last = validLast;
        if (first < 0) first = 0;
        if (last >= keyframeCount) last = keyframeCount - 1;
        if (first >= last || seqTime <= times[first]) {
            System.arraycopy(keyframes[first], 0, out, 0, componentCount);
            return true;
        }
        if (seqTime >= times[last]) {
            System.arraycopy(keyframes[last], 0, out, 0, componentCount);
            return true;
        }
        int idx = first;
        while (idx + 1 < last && times[idx + 1] <= seqTime) {
            idx++;
        }
        if (interpolationType == STEP) {
            System.arraycopy(keyframes[idx], 0, out, 0, componentCount);
            return true;
        }
        int t0 = times[idx];
        int t1 = times[idx + 1];
        float alpha = (t1 > t0) ? ((seqTime - (float) t0) / (float) (t1 - t0)) : 0.0f;
        float[] k0 = keyframes[idx];
        float[] k1 = keyframes[idx + 1];
        if ((interpolationType == SLERP || interpolationType == SQUAD) && componentCount == 4) {
            float x0 = k0[0], y0 = k0[1], z0 = k0[2], w0 = k0[3];
            float x1 = k1[0], y1 = k1[1], z1 = k1[2], w1 = k1[3];
            float dot = x0 * x1 + y0 * y1 + z0 * z1 + w0 * w1;
            if (dot < 0.0f) {
                x1 = -x1; y1 = -y1; z1 = -z1; w1 = -w1;
            }
            float rx = x0 + (x1 - x0) * alpha;
            float ry = y0 + (y1 - y0) * alpha;
            float rz = z0 + (z1 - z0) * alpha;
            float rw = w0 + (w1 - w0) * alpha;
            out[0] = rx; out[1] = ry; out[2] = rz; out[3] = rw;
        } else {
            for (int c = 0; c < componentCount; c++) {
                out[c] = k0[c] + (k1[c] - k0[c]) * alpha;
            }
        }
        return true;
    }
}
