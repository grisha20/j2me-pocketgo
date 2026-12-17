package com.mascotcapsule.micro3d.v3;

public class AffineTrans {
    public int m00 = 4096, m01 = 0,    m02 = 0,    m03 = 0;
    public int m10 = 0,    m11 = 4096, m12 = 0,    m13 = 0;
    public int m20 = 0,    m21 = 0,    m22 = 4096, m23 = 0;

    public AffineTrans() {}
    public AffineTrans(AffineTrans a) { set(a); }

    public AffineTrans(int m00, int m01, int m02, int m03,
                       int m10, int m11, int m12, int m13,
                       int m20, int m21, int m22, int m23) {
        set(m00, m01, m02, m03, m10, m11, m12, m13, m20, m21, m22, m23);
    }

    public AffineTrans(int[][] a) { set(a); }
    public AffineTrans(int[] a) { set(a); }

    public final void setIdentity() {
        m00 = 4096; m01 = 0;    m02 = 0;    m03 = 0;
        m10 = 0;    m11 = 4096; m12 = 0;    m13 = 0;
        m20 = 0;    m21 = 0;    m22 = 4096; m23 = 0;
    }

    public final void set(AffineTrans a) {
        m00 = a.m00; m01 = a.m01; m02 = a.m02; m03 = a.m03;
        m10 = a.m10; m11 = a.m11; m12 = a.m12; m13 = a.m13;
        m20 = a.m20; m21 = a.m21; m22 = a.m22; m23 = a.m23;
    }

    public final void set(int m00, int m01, int m02, int m03,
                          int m10, int m11, int m12, int m13,
                          int m20, int m21, int m22, int m23) {
        this.m00 = m00; this.m01 = m01; this.m02 = m02; this.m03 = m03;
        this.m10 = m10; this.m11 = m11; this.m12 = m12; this.m13 = m13;
        this.m20 = m20; this.m21 = m21; this.m22 = m22; this.m23 = m23;
    }

    public final void set(int[][] a) {
        set(a[0][0], a[0][1], a[0][2], a[0][3],
            a[1][0], a[1][1], a[1][2], a[1][3],
            a[2][0], a[2][1], a[2][2], a[2][3]);
    }

    public final void set(int[] a) {
        set(a[0], a[1], a[2], a[3], a[4], a[5], a[6], a[7], a[8], a[9], a[10], a[11]);
    }

    public final void get(int[] a) {
        if (a == null || a.length < 12) throw new IllegalArgumentException();
        a[0] = m00; a[1] = m01; a[2]  = m02; a[3]  = m03;
        a[4] = m10; a[5] = m11; a[6]  = m12; a[7]  = m13;
        a[8] = m20; a[9] = m21; a[10] = m22; a[11] = m23;
    }

    public void setRotation(Vector3D v, int r) {
        if (v == null) throw new NullPointerException();
        double len = Math.sqrt((double) v.x * v.x + (double) v.y * v.y + (double) v.z * v.z);
        if (len < 1e-6) {
            setIdentity();
            return;
        }
        double x = v.x / len, y = v.y / len, z = v.z / len;
        double rad = r * (2.0 * Math.PI / 4096.0);
        double c = Math.cos(rad), s = Math.sin(rad), ic = 1.0 - c;
        m00 = (int) Math.round((x * x * ic + c) * 4096.0);
        m01 = (int) Math.round((x * y * ic - z * s) * 4096.0);
        m02 = (int) Math.round((x * z * ic + y * s) * 4096.0);
        m03 = 0;
        m10 = (int) Math.round((y * x * ic + z * s) * 4096.0);
        m11 = (int) Math.round((y * y * ic + c) * 4096.0);
        m12 = (int) Math.round((y * z * ic - x * s) * 4096.0);
        m13 = 0;
        m20 = (int) Math.round((z * x * ic - y * s) * 4096.0);
        m21 = (int) Math.round((z * y * ic + x * s) * 4096.0);
        m22 = (int) Math.round((z * z * ic + c) * 4096.0);
        m23 = 0;
    }

    public void rotationV(Vector3D v, int r) { setRotation(v, r); }

    private static int fastSin4096(int angle4096) {
        int a = (angle4096 << 4) & 0xFFFF;
        if (a >= 16384 && a < 49152) a = (32768 - a) & 0xFFFF;
        int t = (short) a;
        long u2 = ((long) t * t) >> 14;
        long p = -297L;
        p = 5223L + ((p * u2) >> 14);
        p = -42334L + ((p * u2) >> 14);
        p = 102944L + ((p * u2) >> 14);
        int q16 = (int) ((p * t) >> 14);
        return (q16 >= 0) ? ((q16 + 8) >> 4) : -((-q16 + 8) >> 4);
    }

    private static int fastCos4096(int angle4096) {
        return fastSin4096(angle4096 + 1024);
    }

    public void setRotationX(int angle) {
        int c = fastCos4096(angle);
        int s = fastSin4096(angle);
        set(4096, 0, 0, 0,  0, c, -s, 0,  0, s, c, 0);
    }

    public void setRotationY(int angle) {
        int c = fastCos4096(angle);
        int s = fastSin4096(angle);
        set(c, 0, s, 0,  0, 4096, 0, 0,  -s, 0, c, 0);
    }

    public void setRotationZ(int angle) {
        int c = fastCos4096(angle);
        int s = fastSin4096(angle);
        set(c, -s, 0, 0,  s, c, 0, 0,  0, 0, 4096, 0);
    }

    public void rotationX(int angle) { setRotationX(angle); }
    public void rotationY(int angle) { setRotationY(angle); }
    public void rotationZ(int angle) { setRotationZ(angle); }

    public void setViewTrans(Vector3D pos, Vector3D look, Vector3D up) {
        /* Mascot Capsule v3: 'look' is camera view direction vector.
           If look is (0,0,0) (legacy target-origin caller), look from pos toward origin. */
        int lzX = (look.x == 0 && look.y == 0 && look.z == 0) ? pos.x : -look.x;
        int lzY = (look.x == 0 && look.y == 0 && look.z == 0) ? pos.y : -look.y;
        int lzZ = (look.x == 0 && look.y == 0 && look.z == 0) ? pos.z : -look.z;
        Vector3D z = new Vector3D(lzX, lzY, lzZ);
        z.unit();
        Vector3D x = Vector3D.outerProduct(up, z);
        x.unit();
        Vector3D y = Vector3D.outerProduct(z, x);
        y.unit();
        m00 = x.x; m01 = x.y; m02 = x.z; m03 = -((x.x * pos.x + x.y * pos.y + x.z * pos.z) >> 12);
        m10 = y.x; m11 = y.y; m12 = y.z; m13 = -((y.x * pos.x + y.y * pos.y + y.z * pos.z) >> 12);
        m20 = z.x; m21 = z.y; m22 = z.z; m23 = -((z.x * pos.x + z.y * pos.y + z.z * pos.z) >> 12);
    }

    public void lookAt(Vector3D pos, Vector3D look, Vector3D up) {
        setViewTrans(pos, look, up);
    }

    public void mul(AffineTrans t1, AffineTrans t2) {
        int r00 = (t1.m00 * t2.m00 + t1.m01 * t2.m10 + t1.m02 * t2.m20) >> 12;
        int r01 = (t1.m00 * t2.m01 + t1.m01 * t2.m11 + t1.m02 * t2.m21) >> 12;
        int r02 = (t1.m00 * t2.m02 + t1.m01 * t2.m12 + t1.m02 * t2.m22) >> 12;
        int r03 = ((t1.m00 * t2.m03 + t1.m01 * t2.m13 + t1.m02 * t2.m23) >> 12) + t1.m03;

        int r10 = (t1.m10 * t2.m00 + t1.m11 * t2.m10 + t1.m12 * t2.m20) >> 12;
        int r11 = (t1.m10 * t2.m01 + t1.m11 * t2.m11 + t1.m12 * t2.m21) >> 12;
        int r12 = (t1.m10 * t2.m02 + t1.m11 * t2.m12 + t1.m12 * t2.m22) >> 12;
        int r13 = ((t1.m10 * t2.m03 + t1.m11 * t2.m13 + t1.m12 * t2.m23) >> 12) + t1.m13;

        int r20 = (t1.m20 * t2.m00 + t1.m21 * t2.m10 + t1.m22 * t2.m20) >> 12;
        int r21 = (t1.m20 * t2.m01 + t1.m21 * t2.m11 + t1.m22 * t2.m21) >> 12;
        int r22 = (t1.m20 * t2.m02 + t1.m21 * t2.m12 + t1.m22 * t2.m22) >> 12;
        int r23 = ((t1.m20 * t2.m03 + t1.m21 * t2.m13 + t1.m22 * t2.m23) >> 12) + t1.m23;
        set(r00, r01, r02, r03, r10, r11, r12, r13, r20, r21, r22, r23);
    }

    public void mul(AffineTrans t) {
        mul(this, t);
    }

    public void multiply(AffineTrans t1, AffineTrans t2) {
        mul(t1, t2);
    }

    public void multiply(AffineTrans t) {
        mul(this, t);
    }

    public Vector3D transform(Vector3D v) {
        return new Vector3D(
            ((m00 * v.x + m01 * v.y + m02 * v.z) >> 12) + m03,
            ((m10 * v.x + m11 * v.y + m12 * v.z) >> 12) + m13,
            ((m20 * v.x + m21 * v.y + m22 * v.z) >> 12) + m23
        );
    }

    private final int[] viewQ16Buf = new int[16];

    boolean hasNegativeDeterminant() {
        long c0 = (long) m11 * m22 - (long) m12 * m21;
        long c1 = (long) m12 * m20 - (long) m10 * m22;
        long c2 = (long) m10 * m21 - (long) m11 * m20;
        long det = (long) m00 * c0 + (long) m01 * c1 + (long) m02 * c2;
        return det < 0L;
    }

    /* Column-major Q16.16 (Mascot 4096 == 1.0 -> * 16) */
    public int[] toViewQ16() {
        viewQ16Buf[0]  = m00 << 4; viewQ16Buf[1]  = m10 << 4; viewQ16Buf[2]  = m20 << 4; viewQ16Buf[3]  = 0;
        viewQ16Buf[4]  = m01 << 4; viewQ16Buf[5]  = m11 << 4; viewQ16Buf[6]  = m21 << 4; viewQ16Buf[7]  = 0;
        viewQ16Buf[8]  = m02 << 4; viewQ16Buf[9]  = m12 << 4; viewQ16Buf[10] = m22 << 4; viewQ16Buf[11] = 0;
        viewQ16Buf[12] = m03 << 16; viewQ16Buf[13] = m13 << 16; viewQ16Buf[14] = m23 << 16; viewQ16Buf[15] = 65536;
        return viewQ16Buf;
    }
}
