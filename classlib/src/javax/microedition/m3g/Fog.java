package javax.microedition.m3g;

public class Fog extends Object3D {
    public static final int EXPONENTIAL = 80;
    public static final int LINEAR      = 81;

    private int mode = LINEAR;
    private float density = 1.0f;
    private float near;
    private float far = 1.0f;
    private int color;

    public void setMode(int mode) {
        if (mode != EXPONENTIAL && mode != LINEAR) throw new IllegalArgumentException();
        this.mode = mode;
    }

    public int getMode() { return mode; }

    public void setLinear(float near, float far) {
        this.near = near;
        this.far = far;
    }

    public float getNearDistance() { return near; }
    public float getFarDistance() { return far; }

    public void setDensity(float density) {
        if (density < 0.0f) throw new IllegalArgumentException();
        this.density = density;
    }

    public float getDensity() { return density; }

    public void setColor(int RGB) { this.color = RGB & 0x00FFFFFF; }
    public int getColor() { return color; }
}
