package javax.microedition.m3g;

public class TriangleStripArray extends IndexBuffer {
    public TriangleStripArray(int firstIndex, int[] stripLengths) {
        if (stripLengths == null || stripLengths.length == 0) {
            throw new IllegalArgumentException();
        }
        int totalTris = 0;
        for (int len : stripLengths) {
            if (len < 3) throw new IllegalArgumentException();
            totalTris += (len - 2);
        }
        triIndices = new short[totalTris * 3];
        int src = firstIndex;
        int dst = 0;
        for (int len : stripLengths) {
            for (int i = 0; i < len - 2; i++) {
                int i0 = src + i;
                int i1 = src + i + 1;
                int i2 = src + i + 2;
                if ((i & 1) == 0) {
                    triIndices[dst++] = (short) i0;
                    triIndices[dst++] = (short) i1;
                    triIndices[dst++] = (short) i2;
                } else {
                    triIndices[dst++] = (short) i1;
                    triIndices[dst++] = (short) i0;
                    triIndices[dst++] = (short) i2;
                }
            }
            src += len;
        }
    }

    public TriangleStripArray(int[] indices, int[] stripLengths) {
        if (indices == null || stripLengths == null || stripLengths.length == 0) {
            throw new IllegalArgumentException();
        }
        int totalTris = 0;
        int needed = 0;
        for (int len : stripLengths) {
            if (len < 3) throw new IllegalArgumentException();
            totalTris += (len - 2);
            needed += len;
        }
        if (needed > indices.length) throw new IndexOutOfBoundsException();

        triIndices = new short[totalTris * 3];
        int src = 0;
        int dst = 0;
        for (int len : stripLengths) {
            for (int i = 0; i < len - 2; i++) {
                int i0 = indices[src + i];
                int i1 = indices[src + i + 1];
                int i2 = indices[src + i + 2];
                if ((i & 1) == 0) {
                    triIndices[dst++] = (short) i0;
                    triIndices[dst++] = (short) i1;
                    triIndices[dst++] = (short) i2;
                } else {
                    triIndices[dst++] = (short) i1;
                    triIndices[dst++] = (short) i0;
                    triIndices[dst++] = (short) i2;
                }
            }
            src += len;
        }
    }
}
