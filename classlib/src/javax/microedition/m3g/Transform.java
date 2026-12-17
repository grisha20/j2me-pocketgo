package javax.microedition.m3g;

public class Transform {
    /* Column-major 4x4 float matrix (M3G convention) */
    private final float[] m = new float[16];
    private final int[] q16 = new int[16];
    private boolean q16Dirty = true;

    private static final float[] TMP_MUL = new float[16];

    public Transform() { setIdentity(); }
    public Transform(Transform transform) { set(transform); }

    public void setIdentity() {
        for (int i = 0; i < 16; i++) m[i] = 0.0f;
        m[0] = m[5] = m[10] = m[15] = 1.0f;
        q16Dirty = true;
    }

    public void set(Transform transform) {
        System.arraycopy(transform.m, 0, this.m, 0, 16);
        if (!transform.q16Dirty) {
            System.arraycopy(transform.q16, 0, this.q16, 0, 16);
            this.q16Dirty = false;
        } else {
            this.q16Dirty = true;
        }
    }

    public void set(float[] matrix) {
        if (matrix == null || matrix.length < 16) throw new IllegalArgumentException();
        for (int r = 0; r < 4; r++) {
            for (int c = 0; c < 4; c++) {
                m[c * 4 + r] = matrix[r * 4 + c];
            }
        }
        q16Dirty = true;
    }

    public void get(float[] matrix) {
        if (matrix == null || matrix.length < 16) throw new IllegalArgumentException();
        for (int r = 0; r < 4; r++) {
            for (int c = 0; c < 4; c++) {
                matrix[r * 4 + c] = m[c * 4 + r];
            }
        }
    }

    public void postTranslate(float tx, float ty, float tz) {
        if (tx == 0.0f && ty == 0.0f && tz == 0.0f) return;
        m[12] += m[0] * tx + m[4] * ty + m[8]  * tz;
        m[13] += m[1] * tx + m[5] * ty + m[9]  * tz;
        m[14] += m[2] * tx + m[6] * ty + m[10] * tz;
        m[15] += m[3] * tx + m[7] * ty + m[11] * tz;
        q16Dirty = true;
    }

    public void postScale(float sx, float sy, float sz) {
        if (sx == 1.0f && sy == 1.0f && sz == 1.0f) return;
        m[0] *= sx; m[1] *= sx; m[2]  *= sx; m[3]  *= sx;
        m[4] *= sy; m[5] *= sy; m[6]  *= sy; m[7]  *= sy;
        m[8] *= sz; m[9] *= sz; m[10] *= sz; m[11] *= sz;
        q16Dirty = true;
    }

    public void postRotate(float angleDeg, float ax, float ay, float az) {
        if (angleDeg == 0.0f) return;
        double len = Math.sqrt(ax * ax + ay * ay + az * az);
        if (len < 1e-6) return;
        double x = ax / len, y = ay / len, z = az / len;
        double rad = Math.toRadians(angleDeg);
        double c = Math.cos(rad), s = Math.sin(rad), ic = 1.0 - c;
        float r00 = (float)(x * x * ic + c),     r01 = (float)(x * y * ic - z * s), r02 = (float)(x * z * ic + y * s);
        float r10 = (float)(y * x * ic + z * s), r11 = (float)(y * y * ic + c),     r12 = (float)(y * z * ic - x * s);
        float r20 = (float)(z * x * ic - y * s), r21 = (float)(z * y * ic + x * s), r22 = (float)(z * z * ic + c);

        for (int row = 0; row < 4; row++) {
            float a0 = m[row];
            float a1 = m[4 + row];
            float a2 = m[8 + row];
            TMP_MUL[row]     = a0 * r00 + a1 * r10 + a2 * r20;
            TMP_MUL[4 + row] = a0 * r01 + a1 * r11 + a2 * r21;
            TMP_MUL[8 + row] = a0 * r02 + a1 * r12 + a2 * r22;
        }
        System.arraycopy(TMP_MUL, 0, m, 0, 12);
        q16Dirty = true;
    }

    public void postMultiply(Transform transform) {
        float[] tm = transform.m;
        for (int col = 0; col < 4; col++) {
            int c4 = col << 2;
            float b0 = tm[c4];
            float b1 = tm[c4 + 1];
            float b2 = tm[c4 + 2];
            float b3 = tm[c4 + 3];
            TMP_MUL[c4]     = m[0] * b0 + m[4] * b1 + m[8]  * b2 + m[12] * b3;
            TMP_MUL[c4 + 1] = m[1] * b0 + m[5] * b1 + m[9]  * b2 + m[13] * b3;
            TMP_MUL[c4 + 2] = m[2] * b0 + m[6] * b1 + m[10] * b2 + m[14] * b3;
            TMP_MUL[c4 + 3] = m[3] * b0 + m[7] * b1 + m[11] * b2 + m[15] * b3;
        }
        System.arraycopy(TMP_MUL, 0, m, 0, 16);
        q16Dirty = true;
    }

    public void invert() {
        float m0 = m[0],  m1 = m[1],  m2 = m[2],  m3 = m[3];
        float m4 = m[4],  m5 = m[5],  m6 = m[6],  m7 = m[7];
        float m8 = m[8],  m9 = m[9],  m10 = m[10], m11 = m[11];
        float m12 = m[12], m13 = m[13], m14 = m[14], m15 = m[15];

        float s0 = m0 * m5 - m1 * m4;
        float s1 = m0 * m6 - m2 * m4;
        float s2 = m0 * m7 - m3 * m4;
        float s3 = m1 * m6 - m2 * m5;
        float s4 = m1 * m7 - m3 * m5;
        float s5 = m2 * m7 - m3 * m6;

        float c5 = m10 * m15 - m11 * m14;
        float c4 = m9 * m15 - m11 * m13;
        float c3 = m9 * m14 - m10 * m13;
        float c2 = m8 * m15 - m11 * m12;
        float c1 = m8 * m14 - m10 * m12;
        float c0 = m8 * m13 - m9 * m12;

        float det = s0 * c5 - s1 * c4 + s2 * c3 + s3 * c2 - s4 * c1 + s5 * c0;
        if (Math.abs(det) < 1e-12f) {
            return;
        }
        float invDet = 1.0f / det;

        m[0]  = ( m5 * c5 - m6 * c4 + m7 * c3) * invDet;
        m[1]  = (-m1 * c5 + m2 * c4 - m3 * c3) * invDet;
        m[2]  = ( m13 * s5 - m14 * s4 + m15 * s3) * invDet;
        m[3]  = (-m9 * s5 + m10 * s4 - m11 * s3) * invDet;

        m[4]  = (-m4 * c5 + m6 * c2 - m7 * c1) * invDet;
        m[5]  = ( m0 * c5 - m2 * c2 + m3 * c1) * invDet;
        m[6]  = (-m12 * s5 + m14 * s2 - m15 * s1) * invDet;
        m[7]  = ( m8 * s5 - m10 * s2 + m11 * s1) * invDet;

        m[8]  = ( m4 * c4 - m5 * c2 + m7 * c0) * invDet;
        m[9]  = (-m0 * c4 + m1 * c2 - m3 * c0) * invDet;
        m[10] = ( m12 * s4 - m13 * s2 + m15 * s0) * invDet;
        m[11] = (-m8 * s4 + m9 * s2 - m11 * s0) * invDet;

        m[12] = (-m4 * c3 + m5 * c1 - m6 * c0) * invDet;
        m[13] = ( m0 * c3 - m1 * c1 + m2 * c0) * invDet;
        m[14] = (-m12 * s3 + m13 * s1 - m14 * s0) * invDet;
        m[15] = ( m8 * s3 - m9 * s1 + m10 * s0) * invDet;

        q16Dirty = true;
    }

    static int floatToQ16(float f) {
        int bits = Float.floatToRawIntBits(f);
        if ((bits & 0x7FFFFFFF) > 0x7F800000) return 0;
        int exp = ((bits >>> 23) & 0xFF) - 127;
        if (exp < -16) return 0;
        int sign = bits & 0x80000000;
        if (exp >= 15) return sign != 0 ? Integer.MIN_VALUE : Integer.MAX_VALUE;
        int mant = (bits & 0x007FFFFF) | 0x00800000;
        int shift = exp - 7;
        int mag = (shift >= 0) ? (mant << shift) : (mant >>> -shift);
        return sign != 0 ? -mag : mag;
    }

    static long floatToQ32(float f) {
        int bits = Float.floatToRawIntBits(f);
        if ((bits & 0x7FFFFFFF) > 0x7F800000) return 0L;
        int exp = ((bits >>> 23) & 0xFF) - 127;
        if (exp < -32) return 0L;
        int sign = bits & 0x80000000;
        if (exp >= 31) return sign != 0 ? Long.MIN_VALUE : Long.MAX_VALUE;
        long mant = (bits & 0x007FFFFFL) | 0x00800000L;
        int shift = exp + 9;
        long mag = (shift >= 0) ? (mant << shift) : (mant >>> -shift);
        return sign != 0 ? -mag : mag;
    }

    public int[] toQ16() {
        if (q16Dirty) {
            for (int i = 0; i < 16; i++) {
                q16[i] = floatToQ16(m[i]);
            }
            q16Dirty = false;
        }
        return q16;
    }

    public void markQ16Dirty() { q16Dirty = true; }

    public boolean isIdentity() {
        return m[0] == 1.0f && m[5] == 1.0f && m[10] == 1.0f && m[15] == 1.0f
            && m[12] == 0.0f && m[13] == 0.0f && m[14] == 0.0f
            && m[1] == 0.0f && m[2] == 0.0f && m[3] == 0.0f
            && m[4] == 0.0f && m[6] == 0.0f && m[7] == 0.0f
            && m[8] == 0.0f && m[9] == 0.0f && m[11] == 0.0f;
    }

    public float[] internalRaw() { return m; }
}
