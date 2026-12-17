package javax.microedition.m3g;

public class VertexBuffer extends Object3D {
    private VertexArray positions;
    private float posScale = 1.0f;
    private final float[] posBias = new float[3];

    private VertexArray normals;
    private VertexArray colors;
    private int defaultColor = 0xFFFFFFFF;

    private final VertexArray[] texCoords = new VertexArray[4];
    private final float[] tcScale = new float[] { 1.0f, 1.0f, 1.0f, 1.0f };
    private final float[][] tcBias = new float[4][3];

    private int[] cachedPosQ16;
    private float[] cachedBounds;
    private int[] cachedBoundsQ16;
    private int[][] cachedUvQ16 = new int[4][];
    private int[] cachedColorsArgb;
    private boolean cachedColorsChecked;
    private short[] cachedNormalsQ14;

    public int getVertexCount() {
        if (positions != null) return positions.getVertexCount();
        if (normals != null) return normals.getVertexCount();
        if (colors != null) return colors.getVertexCount();
        for (int i = 0; i < texCoords.length; i++) {
            if (texCoords[i] != null) return texCoords[i].getVertexCount();
        }
        return 0;
    }

    public void setPositions(VertexArray positions, float scale, float[] bias) {
        this.positions = positions;
        this.posScale = scale;
        posBias[0] = posBias[1] = posBias[2] = 0.0f;
        if (bias != null) {
            for (int i = 0; i < 3 && i < bias.length; i++) posBias[i] = bias[i];
        }
        this.cachedPosQ16 = null;
        this.cachedBounds = null;
        this.cachedBoundsQ16 = null;
    }

    public VertexArray getPositions(float[] scaleBias) {
        if (scaleBias != null && scaleBias.length >= 4) {
            scaleBias[0] = posScale;
            scaleBias[1] = posBias[0];
            scaleBias[2] = posBias[1];
            scaleBias[3] = posBias[2];
        }
        return positions;
    }

    public void setTexCoords(int index, VertexArray texCoords, float scale, float[] bias) {
        if (index < 0 || index >= this.texCoords.length) throw new IndexOutOfBoundsException();
        this.texCoords[index] = texCoords;
        this.tcScale[index] = scale;
        tcBias[index][0] = tcBias[index][1] = tcBias[index][2] = 0.0f;
        if (bias != null) {
            for (int i = 0; i < 3 && i < bias.length; i++) tcBias[index][i] = bias[i];
        }
        this.cachedUvQ16[index] = null;
    }

    public VertexArray getTexCoords(int index, float[] scaleBias) {
        if (scaleBias != null && scaleBias.length >= 4) {
            scaleBias[0] = tcScale[index];
            scaleBias[1] = tcBias[index][0];
            scaleBias[2] = tcBias[index][1];
            scaleBias[3] = tcBias[index][2];
        }
        return texCoords[index];
    }

    public void setNormals(VertexArray normals) {
        this.normals = normals;
        this.cachedNormalsQ14 = null;
    }

    public VertexArray getNormals() { return normals; }

    public void setColors(VertexArray colors) {
        this.colors = colors;
        this.cachedColorsArgb = null;
        this.cachedColorsChecked = false;
    }

    public VertexArray getColors() { return colors; }

    public void setDefaultColor(int ARGB) {
        this.defaultColor = ARGB;
        this.cachedColorsArgb = null;
        this.cachedColorsChecked = false;
    }

    public int getDefaultColor() { return defaultColor; }

    public int[] flattenPositionsQ16() {
        if (positions == null) return null;
        if (cachedPosQ16 != null) return cachedPosQ16;
        int n = positions.getVertexCount();
        int comp = positions.getComponentCount();
        int[] out = new int[n * 3];
        byte[] b = positions.internalBytes();
        short[] s = positions.internalShorts();
        if (Math.abs(posScale) < 131072.0f && Math.abs(posBias[0]) < 131072.0f &&
            Math.abs(posBias[1]) < 131072.0f && Math.abs(posBias[2]) < 131072.0f) {
            long scQ32 = Transform.floatToQ32(posScale);
            long b0Q32 = Transform.floatToQ32(posBias[0]);
            long b1Q32 = Transform.floatToQ32(posBias[1]);
            long b2Q32 = Transform.floatToQ32(posBias[2]);
            int b1Q16 = (int) (b1Q32 >> 16);
            int b2Q16 = (int) (b2Q32 >> 16);
            if (b != null) {
                for (int i = 0; i < n; i++) {
                    int base = i * comp;
                    int dst = i * 3;
                    out[dst]     = (int) ((b[base] * scQ32 + b0Q32) >> 16);
                    out[dst + 1] = (comp >= 2) ? (int) ((b[base + 1] * scQ32 + b1Q32) >> 16) : b1Q16;
                    out[dst + 2] = (comp >= 3) ? (int) ((b[base + 2] * scQ32 + b2Q32) >> 16) : b2Q16;
                }
            } else {
                for (int i = 0; i < n; i++) {
                    int base = i * comp;
                    int dst = i * 3;
                    out[dst]     = (int) ((s[base] * scQ32 + b0Q32) >> 16);
                    out[dst + 1] = (comp >= 2) ? (int) ((s[base + 1] * scQ32 + b1Q32) >> 16) : b1Q16;
                    out[dst + 2] = (comp >= 3) ? (int) ((s[base + 2] * scQ32 + b2Q32) >> 16) : b2Q16;
                }
            }
        } else {
            float sc = posScale * 65536.0f;
            float b0 = posBias[0] * 65536.0f;
            float b1 = posBias[1] * 65536.0f;
            float b2 = posBias[2] * 65536.0f;
            if (b != null) {
                for (int i = 0; i < n; i++) {
                    int base = i * comp;
                    int dst = i * 3;
                    out[dst]     = (int) (b[base] * sc + b0);
                    out[dst + 1] = (comp >= 2) ? (int) (b[base + 1] * sc + b1) : (int) b1;
                    out[dst + 2] = (comp >= 3) ? (int) (b[base + 2] * sc + b2) : (int) b2;
                }
            } else {
                for (int i = 0; i < n; i++) {
                    int base = i * comp;
                    int dst = i * 3;
                    out[dst]     = (int) (s[base] * sc + b0);
                    out[dst + 1] = (comp >= 2) ? (int) (s[base + 1] * sc + b1) : (int) b1;
                    out[dst + 2] = (comp >= 3) ? (int) (s[base + 2] * sc + b2) : (int) b2;
                }
            }
        }
        cachedPosQ16 = out;
        if (n > 0) {
            int minX = out[0], minY = out[1], minZ = out[2];
            int maxX = minX, maxY = minY, maxZ = minZ;
            for (int i = 3; i + 2 < out.length; i += 3) {
                int x = out[i], y = out[i + 1], z = out[i + 2];
                if (x < minX) minX = x; else if (x > maxX) maxX = x;
                if (y < minY) minY = y; else if (y > maxY) maxY = y;
                if (z < minZ) minZ = z; else if (z > maxZ) maxZ = z;
            }
            cachedBoundsQ16 = new int[] { minX, minY, minZ, maxX, maxY, maxZ };
        } else {
            cachedBoundsQ16 = null;
        }
        return out;
    }

    public int[] getLocalBoundsQ16() {
        if (cachedBoundsQ16 != null) return cachedBoundsQ16;
        flattenPositionsQ16();
        return cachedBoundsQ16;
    }

    public float[] getLocalBounds() {
        if (cachedBounds != null) return cachedBounds;
        int[] p = flattenPositionsQ16();
        if (p == null || p.length < 3) return null;
        int minX = p[0], maxX = p[0];
        int minY = p[1], maxY = p[1];
        int minZ = p[2], maxZ = p[2];
        for (int i = 3; i + 2 < p.length; i += 3) {
            int x = p[i], y = p[i + 1], z = p[i + 2];
            if (x < minX) minX = x; else if (x > maxX) maxX = x;
            if (y < minY) minY = y; else if (y > maxY) maxY = y;
            if (z < minZ) minZ = z; else if (z > maxZ) maxZ = z;
        }
        final float inv = 1.0f / 65536.0f;
        cachedBounds = new float[] {
            minX * inv, minY * inv, minZ * inv,
            maxX * inv, maxY * inv, maxZ * inv
        };
        return cachedBounds;
    }

    public int[] flattenUvQ16(int index) {
        if (index < 0 || index >= texCoords.length || texCoords[index] == null) return null;
        if (cachedUvQ16[index] != null) return cachedUvQ16[index];
        VertexArray va = texCoords[index];
        int n = va.getVertexCount();
        int comp = va.getComponentCount();
        int[] out = new int[n * 2];
        byte[] b = va.internalBytes();
        short[] s = va.internalShorts();
        if (Math.abs(tcScale[index]) < 131072.0f && Math.abs(tcBias[index][0]) < 131072.0f && Math.abs(tcBias[index][1]) < 131072.0f) {
            long scQ32 = Transform.floatToQ32(tcScale[index]);
            long b0Q32 = Transform.floatToQ32(tcBias[index][0]);
            long b1Q32 = Transform.floatToQ32(tcBias[index][1]);
            int b1Q16 = (int) (b1Q32 >> 16);
            if (b != null) {
                for (int i = 0; i < n; i++) {
                    int base = i * comp;
                    int dst = i << 1;
                    out[dst]     = (int) ((b[base] * scQ32 + b0Q32) >> 16);
                    out[dst + 1] = (comp >= 2) ? (int) ((b[base + 1] * scQ32 + b1Q32) >> 16) : b1Q16;
                }
            } else {
                for (int i = 0; i < n; i++) {
                    int base = i * comp;
                    int dst = i << 1;
                    out[dst]     = (int) ((s[base] * scQ32 + b0Q32) >> 16);
                    out[dst + 1] = (comp >= 2) ? (int) ((s[base + 1] * scQ32 + b1Q32) >> 16) : b1Q16;
                }
            }
        } else {
            float sc = tcScale[index] * 65536.0f;
            float b0 = tcBias[index][0] * 65536.0f;
            float b1 = tcBias[index][1] * 65536.0f;
            if (b != null) {
                for (int i = 0; i < n; i++) {
                    int base = i * comp;
                    int dst = i << 1;
                    out[dst]     = (int) (b[base] * sc + b0);
                    out[dst + 1] = (comp >= 2) ? (int) (b[base + 1] * sc + b1) : (int) b1;
                }
            } else {
                for (int i = 0; i < n; i++) {
                    int base = i * comp;
                    int dst = i << 1;
                    out[dst]     = (int) (s[base] * sc + b0);
                    out[dst + 1] = (comp >= 2) ? (int) (s[base + 1] * sc + b1) : (int) b1;
                }
            }
        }
        cachedUvQ16[index] = out;
        return out;
    }

    public int[] flattenColorsArgb() {
        if (colors == null && (defaultColor & 0x00FFFFFF) == 0x00FFFFFF) return null;
        if (cachedColorsChecked) return cachedColorsArgb;
        int n = getVertexCount();
        if (n <= 0) return null;
        int[] out = new int[n];
        boolean allWhite = true;
        if (colors != null) {
            int comp = colors.getComponentCount();
            byte[] b = colors.internalBytes();
            short[] s = colors.internalShorts();
            for (int i = 0; i < n && i < colors.getVertexCount(); i++) {
                int r, g, bl, a = 255;
                if (b != null) {
                    r = b[i * comp] & 0xFF;
                    g = b[i * comp + 1] & 0xFF;
                    bl = (comp >= 3) ? (b[i * comp + 2] & 0xFF) : blZero();
                    if (comp == 4) a = b[i * comp + 3] & 0xFF;
                } else {
                    r = s[i * comp] & 0xFF;
                    g = s[i * comp + 1] & 0xFF;
                    bl = (comp >= 3) ? (s[i * comp + 2] & 0xFF) : 0;
                    if (comp == 4) a = s[i * comp + 3] & 0xFF;
                }
                if (r != 255 || g != 255 || bl != 255) allWhite = false;
                out[i] = (a << 24) | (r << 16) | (g << 8) | bl;
            }
        } else {
            allWhite = false;
            for (int i = 0; i < n; i++) out[i] = defaultColor;
        }
        cachedColorsChecked = true;
        cachedColorsArgb = allWhite ? null : out;
        return cachedColorsArgb;
    }

    private static int blZero() { return 0; }

    public short[] flattenNormalsQ14() {
        if (normals == null) return null;
        if (cachedNormalsQ14 != null) return cachedNormalsQ14;
        int n = normals.getVertexCount();
        int comp = normals.getComponentCount();
        short[] out = new short[n * 3];
        byte[] b = normals.internalBytes();
        short[] s = normals.internalShorts();
        for (int i = 0; i < n; i++) {
            float nx = (b != null) ? (b[i * comp] / 127.0f) : (s[i * comp] / 32767.0f);
            float ny = (comp >= 2) ? ((b != null) ? (b[i * comp + 1] / 127.0f) : (s[i * comp + 1] / 32767.0f)) : 0.0f;
            float nz = (comp >= 3) ? ((b != null) ? (b[i * comp + 2] / 127.0f) : (s[i * comp + 2] / 32767.0f)) : 0.0f;
            double len = Math.sqrt(nx * nx + ny * ny + nz * nz);
            if (len > 1e-6) {
                nx /= (float) len;
                ny /= (float) len;
                nz /= (float) len;
            }
            out[i * 3]     = (short) (nx * 16384.0f);
            out[i * 3 + 1] = (short) (ny * 16384.0f);
            out[i * 3 + 2] = (short) (nz * 16384.0f);
        }
        cachedNormalsQ14 = out;
        return out;
    }
}
