package javax.microedition.m3g;

public class CompositingMode extends Object3D {
    public static final int ALPHA       = 64;
    public static final int ALPHA_ADD   = 65;
    public static final int MODULATE    = 66;
    public static final int MODULATE_X2 = 67;
    public static final int REPLACE     = 68;

    private int blending = REPLACE;
    private float alphaThreshold = 0.0f;
    private boolean depthTest = true;
    private boolean depthWrite = true;
    private boolean colorWrite = true;
    private boolean alphaWrite = true;
    private float depthOffsetFactor;
    private float depthOffsetUnits;

    public void setBlending(int mode) { this.blending = mode; }
    public int getBlending() { return blending; }

    public void setAlphaThreshold(float threshold) { this.alphaThreshold = threshold; }
    public float getAlphaThreshold() { return alphaThreshold; }

    public void setDepthTestEnable(boolean enable) { this.depthTest = enable; }
    public boolean isDepthTestEnabled() { return depthTest; }

    public void setDepthWriteEnable(boolean enable) { this.depthWrite = enable; }
    public boolean isDepthWriteEnabled() { return depthWrite; }

    public void setColorWriteEnable(boolean enable) { this.colorWrite = enable; }
    public boolean isColorWriteEnabled() { return colorWrite; }

    public void setAlphaWriteEnable(boolean enable) { this.alphaWrite = enable; }
    public boolean isAlphaWriteEnabled() { return alphaWrite; }

    public void setDepthOffset(float factor, float units) {
        this.depthOffsetFactor = factor;
        this.depthOffsetUnits = units;
    }

    public float getDepthOffsetFactor() { return depthOffsetFactor; }
    public float getDepthOffsetUnits() { return depthOffsetUnits; }
}
