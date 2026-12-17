package javax.microedition.m3g;

public class PolygonMode extends Object3D {
    public static final int CULL_BACK    = 160;
    public static final int CULL_FRONT   = 161;
    public static final int CULL_NONE    = 162;

    public static final int SHADE_FLAT   = 164;
    public static final int SHADE_SMOOTH = 165;

    public static final int WINDING_CCW  = 168;
    public static final int WINDING_CW   = 169;

    private int culling = CULL_BACK;
    private int winding = WINDING_CCW;
    private int shading = SHADE_SMOOTH;
    private boolean twoSidedLighting;
    private boolean localCameraLighting;
    private boolean perspectiveCorrection;

    public void setCulling(int mode) { this.culling = mode; }
    public int getCulling() { return culling; }

    public void setWinding(int mode) { this.winding = mode; }
    public int getWinding() { return winding; }

    public void setShading(int mode) { this.shading = mode; }
    public int getShading() { return shading; }

    public void setTwoSidedLightingEnable(boolean enable) { this.twoSidedLighting = enable; }
    public boolean isTwoSidedLightingEnabled() { return twoSidedLighting; }

    public void setLocalCameraLightingEnable(boolean enable) { this.localCameraLighting = enable; }
    public boolean isLocalCameraLightingEnabled() { return localCameraLighting; }

    public void setPerspectiveCorrectionEnable(boolean enable) { this.perspectiveCorrection = enable; }
    public boolean isPerspectiveCorrectionEnabled() { return perspectiveCorrection; }
}
