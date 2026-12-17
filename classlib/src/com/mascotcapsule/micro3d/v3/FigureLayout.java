package com.mascotcapsule.micro3d.v3;

public class FigureLayout {
    private AffineTrans affine = new AffineTrans();
    private AffineTrans[] affineArray;
    private int scaleX = 512, scaleY = 512;
    private int centerX = 120, centerY = 160;
    private boolean perspectiveEnabled = false;
    private int zNear = 10, zFar = 4096, fovAngle = 512;

    public FigureLayout() {}
    public FigureLayout(AffineTrans trans, int sx, int sy, int cx, int cy) {
        if (trans != null) this.affine.set(trans);
        this.scaleX = sx;
        this.scaleY = sy;
        this.centerX = cx;
        this.centerY = cy;
        this.perspectiveEnabled = false;
    }

    public AffineTrans getAffineTrans() { return affine; }
    public void setAffineTrans(AffineTrans trans) {
        if (trans != null) this.affine.set(trans);
    }

    public int getScaleX() { return scaleX; }
    public int getScaleY() { return scaleY; }
    public void setScale(int sx, int sy) {
        this.scaleX = sx;
        this.scaleY = sy;
        this.perspectiveEnabled = false;
        this.projDirty = true;
    }

    public int getCenterX() { return centerX; }
    public int getCenterY() { return centerY; }
    public void setCenter(int cx, int cy) {
        this.centerX = cx;
        this.centerY = cy;
        this.projDirty = true;
    }

    public void setPerspective(int zNear, int zFar, int angle) {
        this.perspectiveEnabled = true;
        this.zNear = zNear > 0 ? zNear : 1;
        this.zFar = zFar > this.zNear ? zFar : this.zNear + 1;
        this.fovAngle = angle > 0 ? angle : 512;
        this.projDirty = true;
    }

    public void setPerspective(int zNear, int zFar, int width, int height) {
        this.perspectiveEnabled = true;
        this.zNear = zNear > 0 ? zNear : 1;
        this.zFar = zFar > this.zNear ? zFar : this.zNear + 1;
        /* Approximate fov from width/height at near plane */
        if (height > 0 && this.zNear > 0) {
            double rad = 2.0 * Math.atan((height * 0.5) / this.zNear);
            this.fovAngle = (int) Math.round(Math.toDegrees(rad) * (4096.0 / 360.0));
        }
        this.projDirty = true;
    }

    public void setAffineTransArray(AffineTrans[] trans) {
        this.affineArray = trans;
        if (trans != null && trans.length > 0 && trans[0] != null) setAffineTrans(trans[0]);
    }

    public void selectAffineTrans(int idx) {
        if (affineArray != null && idx >= 0 && idx < affineArray.length && affineArray[idx] != null) {
            setAffineTrans(affineArray[idx]);
        }
    }

    public boolean isPerspective() {
        return perspectiveEnabled;
    }

    private final float[] projMat = new float[16];
    private final int[] projQ16 = new int[16];
    private boolean projDirty = true;
    private int lastVpW = -1, lastVpH = -1, lastOffX = Integer.MIN_VALUE, lastOffY = Integer.MIN_VALUE;

    private static int floatToQ16(float f) {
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

    public int[] toProjectionQ16(int vpW, int vpH) {
        return toProjectionQ16(vpW, vpH, 0, 0);
    }

    public int[] toProjectionQ16(int vpW, int vpH, int offX, int offY) {
        if (!projDirty && vpW == lastVpW && vpH == lastVpH && offX == lastOffX && offY == lastOffY) {
            return projQ16;
        }
        projDirty = false;
        lastVpW = vpW;
        lastVpH = vpH;
        lastOffX = offX;
        lastOffY = offY;
        for (int i = 0; i < 16; i++) projMat[i] = 0.0f;
        float w = (vpW > 0) ? (float) vpW : 240.0f;
        float h = (vpH > 0) ? (float) vpH : 320.0f;
        float cx = (float) (centerX + offX);
        float cy = (float) (centerY + offY);
        if (perspectiveEnabled) {
            double fovyDeg = fovAngle * (360.0 / 4096.0);
            if (fovyDeg < 5.0) fovyDeg = 5.0;
            if (fovyDeg > 160.0) fovyDeg = 160.0;
            double f = 1.0 / Math.tan(Math.toRadians(fovyDeg) * 0.5);
            double aspect = (double) w / (double) h;
            float near = (float) zNear;
            float far = (float) zFar;
            projMat[0]  = (float) (f / aspect);
            projMat[5]  = (float) f;
            projMat[8]  = 1.0f - (2.0f * cx / w);
            projMat[9]  = (2.0f * cy / h) - 1.0f;
            projMat[10] = (far + near) / (near - far);
            projMat[11] = -1.0f;
            projMat[14] = (2.0f * far * near) / (near - far);
        } else {
            /* Mascot Capsule parallel projection:
               sx = (centerX + offX) + x_view * (scaleX / 4096)
               sy = (centerY + offY) - y_view * (scaleY / 4096) */
            projMat[0]  = (2.0f * scaleX) / (4096.0f * w);
            projMat[5]  = (2.0f * scaleY) / (4096.0f * h);
            projMat[10] = -1.0f / 32768.0f;
            projMat[12] = (2.0f * cx / w) - 1.0f;
            projMat[13] = 1.0f - (2.0f * cy / h);
            projMat[15] = 1.0f;
        }
        for (int i = 0; i < 16; i++) projQ16[i] = floatToQ16(projMat[i]);
        return projQ16;
    }
}
