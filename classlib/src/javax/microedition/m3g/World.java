package javax.microedition.m3g;

public class World extends Group {
    private Camera activeCamera;
    private Background background;

    public void setActiveCamera(Camera camera) { this.activeCamera = camera; }
    public Camera getActiveCamera() { return activeCamera; }

    public void setBackground(Background background) { this.background = background; }
    public Background getBackground() { return background; }

    public Object3D find(int userID) {
        Object3D r = super.find(userID);
        if (r != null) return r;
        if (activeCamera != null) {
            r = activeCamera.find(userID);
            if (r != null) return r;
        }
        if (background != null) {
            r = background.find(userID);
            if (r != null) return r;
        }
        return null;
    }
}
