package javax.microedition.m3g;

public class Material extends Object3D {
    public static final int AMBIENT  = 1024;
    public static final int DIFFUSE  = 2048;
    public static final int EMISSIVE = 4096;
    public static final int SPECULAR = 8192;

    private int ambientColor = 0x00333333;
    private int diffuseColor = 0xFFCCCCCC;
    private int emissiveColor = 0;
    private int specularColor = 0;
    private float shininess = 0.0f;
    private boolean vertexColorTracking;

    public void setColor(int target, int ARGB) {
        if ((target & AMBIENT) != 0) ambientColor = ARGB & 0x00FFFFFF;
        if ((target & DIFFUSE) != 0) diffuseColor = ARGB;
        if ((target & EMISSIVE) != 0) emissiveColor = ARGB & 0x00FFFFFF;
        if ((target & SPECULAR) != 0) specularColor = ARGB & 0x00FFFFFF;
    }

    public int getColor(int target) {
        if (target == AMBIENT) return ambientColor;
        if (target == DIFFUSE) return diffuseColor;
        if (target == EMISSIVE) return emissiveColor;
        if (target == SPECULAR) return specularColor;
        return 0;
    }

    public void setShininess(float shininess) { this.shininess = shininess; }
    public float getShininess() { return shininess; }

    public void setVertexColorTrackingEnable(boolean enable) { this.vertexColorTracking = enable; }
    public boolean isVertexColorTrackingEnabled() { return vertexColorTracking; }
}
