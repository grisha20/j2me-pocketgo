package com.mascotcapsule.micro3d.v3;

public class Vector3D {
    public int x;
    public int y;
    public int z;

    public Vector3D() {}
    public Vector3D(Vector3D v) { set(v); }
    public Vector3D(int x, int y, int z) { this.x = x; this.y = y; this.z = z; }

    public final void set(int x, int y, int z) { this.x = x; this.y = y; this.z = z; }
    public final void set(Vector3D v) { this.x = v.x; this.y = v.y; this.z = v.z; }

    public int getX() { return x; }
    public int getY() { return y; }
    public int getZ() { return z; }
    public void setX(int x) { this.x = x; }
    public void setY(int y) { this.y = y; }
    public void setZ(int z) { this.z = z; }

    public void unit() {
        double len = Math.sqrt((double) x * x + (double) y * y + (double) z * z);
        if (len > 1e-6) {
            x = (int) Math.round(x * 4096.0 / len);
            y = (int) Math.round(y * 4096.0 / len);
            z = (int) Math.round(z * 4096.0 / len);
        }
    }

    public int innerProduct(Vector3D v) {
        return x * v.x + y * v.y + z * v.z;
    }

    public void outerProduct(Vector3D v) {
        int nx = y * v.z - z * v.y;
        int ny = z * v.x - x * v.z;
        int nz = x * v.y - y * v.x;
        x = nx; y = ny; z = nz;
    }

    public static int innerProduct(Vector3D v1, Vector3D v2) {
        return v1.x * v2.x + v1.y * v2.y + v1.z * v2.z;
    }

    public static Vector3D outerProduct(Vector3D v1, Vector3D v2) {
        Vector3D r = new Vector3D(v1);
        r.outerProduct(v2);
        return r;
    }
}
