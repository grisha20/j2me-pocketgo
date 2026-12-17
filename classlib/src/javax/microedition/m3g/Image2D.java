package javax.microedition.m3g;

import jar2pocketgo.NativeBridge;
import javax.microedition.lcdui.Image;
import org.teavm.interop.Address;

public class Image2D extends Object3D {
    public static final int ALPHA           = 96;
    public static final int LUMINANCE       = 97;
    public static final int LUMINANCE_ALPHA = 98;
    public static final int RGB             = 99;
    public static final int RGBA            = 100;

    private final int format;
    private final int width;
    private final int height;
    private final Image lcduiImage;

    public Image2D(int format, Object image) {
        this.format = format;
        if (image instanceof Image) {
            this.lcduiImage = (Image) image;
            this.width = lcduiImage.getWidth();
            this.height = lcduiImage.getHeight();
        } else {
            this.lcduiImage = Image.createImage(1, 1);
            this.width = 1;
            this.height = 1;
        }
    }

    public Image2D(int format, int width, int height) {
        if (width <= 0 || height <= 0) throw new IllegalArgumentException();
        this.format = format;
        this.width = width;
        this.height = height;
        this.lcduiImage = Image.createImage(width, height);
    }

    public Image2D(int format, int width, int height, byte[] image) {
        this(format, width, height, image, null);
    }

    public Image2D(int format, int width, int height, byte[] image, byte[] palette) {
        if (width <= 0 || height <= 0 || image == null) throw new IllegalArgumentException();
        this.format = format;
        this.width = width;
        this.height = height;
        int n = width * height;
        int[] argb = new int[n];
        boolean hasAlpha = (format == ALPHA || format == LUMINANCE_ALPHA || format == RGBA);

        if (palette != null) {
            int stride;
            if (format == RGBA) stride = 4;
            else if (format == RGB) stride = 3;
            else if (format == LUMINANCE_ALPHA) stride = 2;
            else stride = 1;
            for (int i = 0; i < n && i < image.length; i++) {
                int idx = (image[i] & 0xFF) * stride;
                if (stride == 4 && idx + 3 < palette.length) {
                    argb[i] = ((palette[idx + 3] & 0xFF) << 24)
                            | ((palette[idx] & 0xFF) << 16)
                            | ((palette[idx + 1] & 0xFF) << 8)
                            | (palette[idx + 2] & 0xFF);
                } else if (stride == 3 && idx + 2 < palette.length) {
                    argb[i] = 0xFF000000
                            | ((palette[idx] & 0xFF) << 16)
                            | ((palette[idx + 1] & 0xFF) << 8)
                            | (palette[idx + 2] & 0xFF);
                } else if (stride == 2 && idx + 1 < palette.length) {
                    int v = palette[idx] & 0xFF;
                    int a = palette[idx + 1] & 0xFF;
                    argb[i] = (a << 24) | (v << 16) | (v << 8) | v;
                } else if (stride == 1 && idx < palette.length) {
                    int v = palette[idx] & 0xFF;
                    argb[i] = (format == ALPHA)
                            ? ((v << 24) | 0x00FFFFFF)
                            : (0xFF000000 | (v << 16) | (v << 8) | v);
                }
            }
        } else {
            for (int i = 0; i < n; i++) {
                if (format == RGB && i * 3 + 2 < image.length) {
                    argb[i] = 0xFF000000
                            | ((image[i * 3] & 0xFF) << 16)
                            | ((image[i * 3 + 1] & 0xFF) << 8)
                            | (image[i * 3 + 2] & 0xFF);
                } else if (format == RGBA && i * 4 + 3 < image.length) {
                    argb[i] = ((image[i * 4 + 3] & 0xFF) << 24)
                            | ((image[i * 4] & 0xFF) << 16)
                            | ((image[i * 4 + 1] & 0xFF) << 8)
                            | (image[i * 4 + 2] & 0xFF);
                } else if (format == LUMINANCE && i < image.length) {
                    int v = image[i] & 0xFF;
                    argb[i] = 0xFF000000 | (v << 16) | (v << 8) | v;
                } else if (format == LUMINANCE_ALPHA && i * 2 + 1 < image.length) {
                    int v = image[i * 2] & 0xFF;
                    int a = image[i * 2 + 1] & 0xFF;
                    argb[i] = (a << 24) | (v << 16) | (v << 8) | v;
                } else if (format == ALPHA && i < image.length) {
                    int a = image[i] & 0xFF;
                    argb[i] = (a << 24) | 0x00FFFFFF;
                }
            }
        }
        this.lcduiImage = Image.createRGBImage(argb, width, height, hasAlpha);
    }

    public int getFormat() { return format; }
    public int getWidth() { return width; }
    public int getHeight() { return height; }
    public boolean isMutable() { return lcduiImage.isMutable(); }

    public void set(int x, int y, int width, int height, byte[] image) {
        if (image == null) throw new NullPointerException();
        if (!isMutable()) throw new IllegalStateException();
        if (x < 0 || y < 0 || width <= 0 || height <= 0 ||
            x + width > this.width || y + height > this.height) {
            throw new IllegalArgumentException();
        }
        int ok = NativeBridge.cImgSetM3gBytes(
            lcduiImage.internalHandle(), x, y, width, height, format,
            Address.ofData(image), image.length
        );
        if (ok == 0) throw new IllegalArgumentException();
    }

    public int internalHandle() {
        return lcduiImage != null ? lcduiImage.internalHandle() : 0;
    }
}
