package javax.microedition.m3g;

public abstract class IndexBuffer extends Object3D {
    protected short[] triIndices;

    public int getIndexCount() {
        return triIndices != null ? triIndices.length : 0;
    }

    public void getIndices(int[] indices) {
        if (indices == null || triIndices == null) return;
        for (int i = 0; i < triIndices.length && i < indices.length; i++) {
            indices[i] = triIndices[i] & 0xFFFF;
        }
    }

    public short[] internalTrianglesU16() {
        return triIndices;
    }
}
