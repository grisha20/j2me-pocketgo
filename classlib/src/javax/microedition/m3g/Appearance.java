package javax.microedition.m3g;

public class Appearance extends Object3D {
    private int layer;
    private PolygonMode polygonMode;
    private CompositingMode compositingMode;
    private Fog fog;
    private Material material;
    private final Texture2D[] textures = new Texture2D[4];

    public void setLayer(int layer) { this.layer = layer; }
    public int getLayer() { return layer; }

    public void setPolygonMode(PolygonMode polygonMode) { this.polygonMode = polygonMode; }
    public PolygonMode getPolygonMode() { return polygonMode; }

    public void setCompositingMode(CompositingMode compositingMode) { this.compositingMode = compositingMode; }
    public CompositingMode getCompositingMode() { return compositingMode; }

    public void setFog(Fog fog) { this.fog = fog; }
    public Fog getFog() { return fog; }

    public void setMaterial(Material material) { this.material = material; }
    public Material getMaterial() { return material; }

    public void setTexture(int index, Texture2D texture) {
        if (index < 0 || index >= textures.length) throw new IndexOutOfBoundsException();
        textures[index] = texture;
    }

    public Texture2D getTexture(int index) {
        if (index < 0 || index >= textures.length) throw new IndexOutOfBoundsException();
        return textures[index];
    }
}
