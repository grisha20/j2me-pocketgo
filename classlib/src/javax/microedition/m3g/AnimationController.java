package javax.microedition.m3g;

public class AnimationController extends Object3D {
    private float speed = 1.0f;
    private float weight = 1.0f;
    private int activeIntervalStart;
    private int activeIntervalEnd;
    private int refWorldTime;
    private float refSequenceTime;

    public void setActiveInterval(int start, int end) {
        this.activeIntervalStart = start;
        this.activeIntervalEnd = end;
    }

    public int getActiveIntervalStart() { return activeIntervalStart; }
    public int getActiveIntervalEnd() { return activeIntervalEnd; }

    public void setSpeed(float speed, int worldTime) {
        this.refSequenceTime = getPosition(worldTime);
        this.refWorldTime = worldTime;
        this.speed = speed;
    }

    public float getSpeed() { return speed; }

    public void setPosition(float sequenceTime, int worldTime) {
        this.refSequenceTime = sequenceTime;
        this.refWorldTime = worldTime;
    }

    public float getPosition(int worldTime) {
        return refSequenceTime + speed * (float) (worldTime - refWorldTime);
    }

    public void setWeight(float weight) {
        if (weight < 0.0f) throw new IllegalArgumentException();
        this.weight = weight;
    }

    public float getWeight() { return weight; }
    public int getRefWorldTime() { return refWorldTime; }
}
