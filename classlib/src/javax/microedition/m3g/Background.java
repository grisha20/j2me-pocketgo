package javax.microedition.m3g;

public class Background extends Object3D {
    public static final int BORDER = 32;
    public static final int REPEAT = 33;

    private int color = 0xFF000000;
    private boolean colorClearEnable = true;
    private boolean depthClearEnable = true;
    private Image2D image;
    private int modeX = BORDER;
    private int modeY = BORDER;
    private int cropX;
    private int cropY;
    private int cropWidth;
    private int cropHeight;

    public void setColor(int ARGB) { this.color = ARGB; }
    public int getColor() { return color; }
    public void setColorClearEnable(boolean enable) { this.colorClearEnable = enable; }
    public boolean isColorClearEnabled() { return colorClearEnable; }
    public void setDepthClearEnable(boolean enable) { this.depthClearEnable = enable; }
    public boolean isDepthClearEnabled() { return depthClearEnable; }

    public void setImage(Image2D image) {
        this.image = image;
        if (image != null) {
            this.cropX = 0;
            this.cropY = 0;
            this.cropWidth = image.getWidth();
            this.cropHeight = image.getHeight();
        } else {
            this.cropX = 0;
            this.cropY = 0;
            this.cropWidth = 0;
            this.cropHeight = 0;
        }
    }

    public Image2D getImage() { return image; }

    public void setImageMode(int modeX, int modeY) {
        if ((modeX != BORDER && modeX != REPEAT) || (modeY != BORDER && modeY != REPEAT)) {
            throw new IllegalArgumentException();
        }
        this.modeX = modeX;
        this.modeY = modeY;
    }

    public int getImageModeX() { return modeX; }
    public int getImageModeY() { return modeY; }

    public void setCrop(int cropX, int cropY, int width, int height) {
        if (width < 0 || height < 0) throw new IllegalArgumentException();
        this.cropX = cropX;
        this.cropY = cropY;
        this.cropWidth = width;
        this.cropHeight = height;
    }

    public int getCropX() { return cropX; }
    public int getCropY() { return cropY; }
    public int getCropWidth() { return cropWidth; }
    public int getCropHeight() { return cropHeight; }
}
