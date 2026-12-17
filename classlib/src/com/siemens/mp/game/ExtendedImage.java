package com.siemens.mp.game;

import javax.microedition.lcdui.Image;

public class ExtendedImage {
    private final Image img;

    public ExtendedImage(Image image) { this.img = image; }
    public Image getImage() { return img; }
    public void clear(byte color) {}
    public void setPixels(byte[] pixels, int x, int y, int width, int height) {}
    public void getPixelBytes(byte[] pixels, int x, int y, int width, int height) {}
    public void blitToScreen(int x, int y) {}
}
