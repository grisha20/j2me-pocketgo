package javax.microedition.m3g;

public class Camera extends Node {
    public static final int GENERIC     = 48;
    public static final int PARALLEL    = 49;
    public static final int PERSPECTIVE = 50;

    private final Transform proj = new Transform();
    private final float[] tmpMat = new float[16];

    public Camera() {
        setPerspective(60.0f, 3.0f / 4.0f, 1.0f, 100.0f);
    }

    public void setPerspective(float fovy, float aspectRatio, float near, float far) {
        double f = 1.0 / Math.tan(Math.toRadians(fovy) * 0.5);
        for (int i = 0; i < 16; i++) tmpMat[i] = 0.0f;
        tmpMat[0]  = (float)(f / aspectRatio);
        tmpMat[5]  = (float)f;
        tmpMat[10] = (far + near) / (near - far);
        tmpMat[11] = (2.0f * far * near) / (near - far);
        tmpMat[14] = -1.0f;
        proj.set(tmpMat);
    }

    public void setParallel(float fovy, float aspectRatio, float near, float far) {
        float h = fovy * 0.5f;
        float w = h * aspectRatio;
        for (int i = 0; i < 16; i++) tmpMat[i] = 0.0f;
        tmpMat[0]  = 1.0f / w;
        tmpMat[5]  = 1.0f / h;
        tmpMat[10] = -2.0f / (far - near);
        tmpMat[11] = -(far + near) / (far - near);
        tmpMat[15] = 1.0f;
        proj.set(tmpMat);
    }

    public void setGeneric(Transform transform) {
        if (transform == null) throw new NullPointerException();
        proj.set(transform);
    }

    public int getProjection(Transform transform) {
        if (transform != null) transform.set(proj);
        return PERSPECTIVE;
    }

    int[] internalProjQ16() {
        return proj.toQ16();
    }
}
