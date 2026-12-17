package com.mascotcapsule.micro3d.v3;

public class Light {
    private Vector3D dir = new Vector3D(0, 0, 4096);
    private int dirIntensity = 4096;
    private int ambIntensity = 1024;

    public Light() {}
    public Light(Vector3D dir, int dirIntensity, int ambIntensity) {
        if (dir != null) this.dir.set(dir);
        this.dirIntensity = dirIntensity;
        this.ambIntensity = ambIntensity;
    }

    public int getDirIntensity() { return dirIntensity; }
    public void setDirIntensity(int dirIntensity) { this.dirIntensity = dirIntensity; }
    public int getAmbIntensity() { return ambIntensity; }
    public void setAmbIntensity(int ambIntensity) { this.ambIntensity = ambIntensity; }
    public Vector3D getDirection() { return dir; }
    public void setDirection(Vector3D v) { if (v != null) this.dir.set(v); }
}
