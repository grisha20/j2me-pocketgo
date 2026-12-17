package javax.microedition.m3g;

public class Light extends Node {
    public static final int AMBIENT     = 128;
    public static final int DIRECTIONAL = 129;
    public static final int OMNI        = 130;
    public static final int SPOT        = 131;

    private int mode = DIRECTIONAL;
    private int color = 0x00FFFFFF;
    private float intensity = 1.0f;
    private float constantAttenuation = 1.0f;
    private float linearAttenuation = 0.0f;
    private float quadraticAttenuation = 0.0f;

    public void setMode(int mode) { this.mode = mode; }
    public int getMode() { return mode; }
    public void setColor(int RGB) { this.color = RGB; }
    public int getColor() { return color; }
    public void setIntensity(float intensity) { this.intensity = intensity; }
    public float getIntensity() { return intensity; }

    public void setAttenuation(float constant, float linear, float quadratic) {
        if (constant < 0.0f || linear < 0.0f || quadratic < 0.0f ||
            (constant == 0.0f && linear == 0.0f && quadratic == 0.0f)) {
            throw new IllegalArgumentException();
        }
        this.constantAttenuation = constant;
        this.linearAttenuation = linear;
        this.quadraticAttenuation = quadratic;
    }

    public float getConstantAttenuation() { return constantAttenuation; }
    public float getLinearAttenuation() { return linearAttenuation; }
    public float getQuadraticAttenuation() { return quadraticAttenuation; }
}
