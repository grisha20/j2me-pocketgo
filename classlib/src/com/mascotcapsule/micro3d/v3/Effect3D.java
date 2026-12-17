package com.mascotcapsule.micro3d.v3;

public class Effect3D {
    public static final int NORMAL_SHADING = 0;
    public static final int TOON_SHADING   = 1;

    private Light light = new Light();
    private int shading = NORMAL_SHADING;
    private boolean semiTransparent;
    private Texture sphereMap;

    public Effect3D() {}
    public Effect3D(Light light, int shading, boolean isEnableTrans, Texture tex) {
        if (light != null) this.light = light;
        this.shading = shading;
        this.semiTransparent = isEnableTrans;
        this.sphereMap = tex;
    }

    public Light getLight() { return light; }
    public void setLight(Light light) { if (light != null) this.light = light; }
    public int getShadingType() { return shading; }
    public void setShadingType(int shading) { this.shading = shading; }
    public int getShading() { return shading; }
    public void setShading(int shading) { this.shading = shading; }
    public boolean isSemiTransparentEnabled() { return semiTransparent; }
    public void setSemiTransparentEnable(boolean isEnable) { this.semiTransparent = isEnable; }
    public void setSemiTransparentEnabled(boolean isEnable) { this.semiTransparent = isEnable; }
    public boolean isTransparency() { return semiTransparent; }
    public void setTransparency(boolean isEnable) { this.semiTransparent = isEnable; }
    public Texture getSphereTexture() { return sphereMap; }
    public void setSphereTexture(Texture tex) { this.sphereMap = tex; }
    public Texture getSphereMap() { return sphereMap; }
    public void setSphereMap(Texture tex) { this.sphereMap = tex; }
    public void setThreshold(int threshold, int high, int low) {}
}
