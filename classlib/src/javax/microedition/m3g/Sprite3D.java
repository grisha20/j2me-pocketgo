package javax.microedition.m3g;

public class Sprite3D extends Node {
    private boolean scaled;
    private Image2D image;
    private Appearance appearance;
    private int cropX;
    private int cropY;
    private int cropW;
    private int cropH;

    public Sprite3D(boolean scaled, Image2D image, Appearance appearance) {
        if (image == null) throw new NullPointerException();
        this.scaled = scaled;
        this.image = image;
        this.appearance = appearance;
        this.cropX = 0;
        this.cropY = 0;
        this.cropW = image.getWidth();
        this.cropH = image.getHeight();
    }

    public boolean isScaled() { return scaled; }

    public void setAppearance(Appearance appearance) { this.appearance = appearance; }
    public Appearance getAppearance() { return appearance; }

    public void setImage(Image2D image) {
        if (image == null) throw new NullPointerException();
        this.image = image;
        this.cropX = 0;
        this.cropY = 0;
        this.cropW = image.getWidth();
        this.cropH = image.getHeight();
    }

    public Image2D getImage() { return image; }

    public void setCrop(int cropX, int cropY, int width, int height) {
        this.cropX = cropX;
        this.cropY = cropY;
        this.cropW = width;
        this.cropH = height;
    }

    public int getCropX() { return cropX; }
    public int getCropY() { return cropY; }
    public int getCropWidth() { return cropW; }
    public int getCropHeight() { return cropH; }
}
