package javax.microedition.m3g;

import java.util.Vector;

public abstract class Object3D {
    private int userID;
    private Object userObject;
    private final Vector animTracks = new Vector();

    public int getUserID() { return userID; }
    public void setUserID(int userID) { this.userID = userID; }
    public Object getUserObject() { return userObject; }
    public void setUserObject(Object userObject) { this.userObject = userObject; }
    public Object3D find(int userID) {
        return (this.userID == userID) ? this : null;
    }
    public int animate(int time) { return 0; }
    public Object3D duplicate() { return this; }

    public void addAnimationTrack(AnimationTrack animationTrack) {
        if (animationTrack == null) throw new NullPointerException();
        if (!animTracks.contains(animationTrack)) animTracks.addElement(animationTrack);
    }

    public AnimationTrack getAnimationTrack(int index) {
        return (AnimationTrack) animTracks.elementAt(index);
    }

    public void removeAnimationTrack(AnimationTrack animationTrack) {
        if (animationTrack != null) animTracks.removeElement(animationTrack);
    }

    public int getAnimationTrackCount() {
        return animTracks.size();
    }
}
