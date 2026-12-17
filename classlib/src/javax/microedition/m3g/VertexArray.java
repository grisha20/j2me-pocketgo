package javax.microedition.m3g;

public class VertexArray extends Object3D {
    private final int numVertices;
    private final int numComponents;
    private final int componentSize;
    private final byte[] bytes;
    private final short[] shorts;

    public VertexArray(int numVertices, int numComponents, int componentSize) {
        if (numVertices < 0 || numComponents < 2 || numComponents > 4 || (componentSize != 1 && componentSize != 2)) {
            throw new IllegalArgumentException();
        }
        this.numVertices = numVertices;
        this.numComponents = numComponents;
        this.componentSize = componentSize;
        int len = numVertices * numComponents;
        if (componentSize == 1) {
            this.bytes = new byte[len];
            this.shorts = null;
        } else {
            this.bytes = null;
            this.shorts = new short[len];
        }
    }

    public void set(int firstVertex, int numVertices, byte[] values) {
        if (componentSize != 1 || values == null || firstVertex < 0 || numVertices < 0
                || firstVertex + numVertices > this.numVertices
                || values.length < numVertices * numComponents) {
            throw new IllegalArgumentException();
        }
        System.arraycopy(values, 0, bytes, firstVertex * numComponents, numVertices * numComponents);
    }

    public void set(int firstVertex, int numVertices, short[] values) {
        if (componentSize != 2 || values == null || firstVertex < 0 || numVertices < 0
                || firstVertex + numVertices > this.numVertices
                || values.length < numVertices * numComponents) {
            throw new IllegalArgumentException();
        }
        System.arraycopy(values, 0, shorts, firstVertex * numComponents, numVertices * numComponents);
    }

    public void get(int firstVertex, int numVertices, byte[] values) {
        if (componentSize != 1 || values == null) throw new IllegalArgumentException();
        System.arraycopy(bytes, firstVertex * numComponents, values, 0, numVertices * numComponents);
    }

    public void get(int firstVertex, int numVertices, short[] values) {
        if (componentSize != 2 || values == null) throw new IllegalArgumentException();
        System.arraycopy(shorts, firstVertex * numComponents, values, 0, numVertices * numComponents);
    }

    public int getComponentCount() { return numComponents; }
    public int getComponentType() { return componentSize; }
    public int getVertexCount() { return numVertices; }

    public byte[] internalBytes() { return bytes; }
    public short[] internalShorts() { return shorts; }
}
