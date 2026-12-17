package javax.microedition.m3g;

public class RayIntersection {
    private Node intersected;
    private float distance;
    private int submeshIndex;
    private final float[] texS = new float[4];
    private final float[] texT = new float[4];
    private float nx, ny, nz = 1.0f;
    private final float[] ray = new float[6];

    public RayIntersection() {}

    void set(Node node, float dist, int submesh,
             float ox, float oy, float oz, float dx, float dy, float dz,
             float nx, float ny, float nz, float s0, float t0) {
        this.intersected = node;
        this.distance = dist;
        this.submeshIndex = submesh;
        this.ray[0] = ox; this.ray[1] = oy; this.ray[2] = oz;
        this.ray[3] = dx; this.ray[4] = dy; this.ray[5] = dz;
        this.nx = nx; this.ny = ny; this.nz = nz;
        this.texS[0] = s0; this.texT[0] = t0;
    }

    public Node getIntersected() { return intersected; }
    public float getDistance() { return distance; }
    public int getSubmeshIndex() { return submeshIndex; }

    public float getTextureS(int index) {
        if (index < 0 || index >= texS.length) throw new IndexOutOfBoundsException();
        return texS[index];
    }

    public float getTextureT(int index) {
        if (index < 0 || index >= texT.length) throw new IndexOutOfBoundsException();
        return texT[index];
    }

    public float getNormalX() { return nx; }
    public float getNormalY() { return ny; }
    public float getNormalZ() { return nz; }

    public void getRay(float[] ray) {
        if (ray == null) throw new NullPointerException();
        if (ray.length < 6) throw new IllegalArgumentException();
        System.arraycopy(this.ray, 0, ray, 0, 6);
    }
}
