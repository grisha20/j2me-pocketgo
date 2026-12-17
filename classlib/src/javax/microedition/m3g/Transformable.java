package javax.microedition.m3g;

public abstract class Transformable extends Object3D {
    private float tx, ty, tz;
    private float sx = 1.0f, sy = 1.0f, sz = 1.0f;
    /* Unit quaternion (qx, qy, qz, qw) representing orientation */
    private float qx = 0.0f, qy = 0.0f, qz = 0.0f, qw = 1.0f;
    private final Transform localTransform = new Transform();
    private boolean hasLocalTransform;
    private final Transform cachedComposite = new Transform();
    private boolean compositeDirty = true;

    public void setTranslation(float tx, float ty, float tz) {
        this.tx = tx; this.ty = ty; this.tz = tz;
        compositeDirty = true;
    }

    public void translate(float tx, float ty, float tz) {
        this.tx += tx; this.ty += ty; this.tz += tz;
        compositeDirty = true;
    }

    public void getTranslation(float[] xyz) {
        if (xyz == null || xyz.length < 3) throw new IllegalArgumentException();
        xyz[0] = tx; xyz[1] = ty; xyz[2] = tz;
    }

    public void setScale(float sx, float sy, float sz) {
        this.sx = sx; this.sy = sy; this.sz = sz;
        compositeDirty = true;
    }

    public void scale(float sx, float sy, float sz) {
        this.sx *= sx; this.sy *= sy; this.sz *= sz;
        compositeDirty = true;
    }

    public void getScale(float[] xyz) {
        if (xyz == null || xyz.length < 3) throw new IllegalArgumentException();
        xyz[0] = sx; xyz[1] = sy; xyz[2] = sz;
    }

    public void setOrientation(float angle, float ax, float ay, float az) {
        compositeDirty = true;
        if (angle == 0.0f) {
            qx = qy = qz = 0.0f; qw = 1.0f;
            return;
        }
        double len = Math.sqrt(ax * ax + ay * ay + az * az);
        if (len < 1e-6) {
            qx = qy = qz = 0.0f; qw = 1.0f;
            return;
        }
        double half = Math.toRadians(angle) * 0.5;
        double s = Math.sin(half) / len;
        qx = (float) (ax * s);
        qy = (float) (ay * s);
        qz = (float) (az * s);
        qw = (float) Math.cos(half);
    }

    public void getOrientation(float[] angleAxis) {
        if (angleAxis == null || angleAxis.length < 4) throw new IllegalArgumentException();
        float cw = qw;
        if (cw > 1.0f) cw = 1.0f;
        if (cw < -1.0f) cw = -1.0f;
        double sinHalf = Math.sqrt(1.0 - cw * cw);
        if (sinHalf > 1e-5) {
            angleAxis[0] = (float) Math.toDegrees(2.0 * Math.acos(cw));
            angleAxis[1] = (float) (qx / sinHalf);
            angleAxis[2] = (float) (qy / sinHalf);
            angleAxis[3] = (float) (qz / sinHalf);
        } else {
            angleAxis[0] = 0.0f; angleAxis[1] = 0.0f; angleAxis[2] = 0.0f; angleAxis[3] = 1.0f;
        }
    }

    public void postRotate(float angle, float ax, float ay, float az) {
        if (angle == 0.0f) return;
        double len = Math.sqrt(ax * ax + ay * ay + az * az);
        if (len < 1e-6) return;
        double half = Math.toRadians(angle) * 0.5;
        double s = Math.sin(half) / len;
        float rx = (float) (ax * s), ry = (float) (ay * s), rz = (float) (az * s), rw = (float) Math.cos(half);
        /* q = q * r */
        float nx = qw * rx + qx * rw + qy * rz - qz * ry;
        float ny = qw * ry - qx * rz + qy * rw + qz * rx;
        float nz = qw * rz + qx * ry - qy * rx + qz * rw;
        float nw = qw * rw - qx * rx - qy * ry - qz * rz;
        setQuatNormalized(nx, ny, nz, nw);
    }

    public void preRotate(float angle, float ax, float ay, float az) {
        if (angle == 0.0f) return;
        double len = Math.sqrt(ax * ax + ay * ay + az * az);
        if (len < 1e-6) return;
        double half = Math.toRadians(angle) * 0.5;
        double s = Math.sin(half) / len;
        float rx = (float) (ax * s), ry = (float) (ay * s), rz = (float) (az * s), rw = (float) Math.cos(half);
        /* q = r * q */
        float nx = rw * qx + rx * qw + ry * qz - rz * qy;
        float ny = rw * qy - rx * qz + ry * qw + rz * qx;
        float nz = rw * qz + rx * qy - ry * qx + rz * qw;
        float nw = rw * qw - rx * qx - ry * qy - rz * qz;
        setQuatNormalized(nx, ny, nz, nw);
    }

    private void setQuatNormalized(float x, float y, float z, float w) {
        double n = Math.sqrt(x * x + y * y + z * z + w * w);
        if (n > 1e-6) {
            qx = (float) (x / n); qy = (float) (y / n); qz = (float) (z / n); qw = (float) (w / n);
        } else {
            qx = qy = qz = 0.0f; qw = 1.0f;
        }
        compositeDirty = true;
    }

    public void setTransform(Transform transform) {
        if (transform != null) {
            localTransform.set(transform);
            hasLocalTransform = true;
        } else {
            localTransform.setIdentity();
            hasLocalTransform = false;
        }
        compositeDirty = true;
    }

    public void getTransform(Transform transform) {
        if (transform == null) throw new NullPointerException();
        transform.set(localTransform);
    }

    public Transform internalCompositeTransform() {
        if (compositeDirty) {
            float[] m = cachedComposite.internalRaw();
            if (qx != 0.0f || qy != 0.0f || qz != 0.0f) {
                float xx = qx * qx, yy = qy * qy, zz = qz * qz;
                float xy = qx * qy, xz = qx * qz, yz = qy * qz;
                float wx = qw * qx, wy = qw * qy, wz = qw * qz;
                m[0]  = (1.0f - 2.0f * (yy + zz)) * sx;
                m[1]  = (2.0f * (xy + wz)) * sx;
                m[2]  = (2.0f * (xz - wy)) * sx;
                m[3]  = 0.0f;
                m[4]  = (2.0f * (xy - wz)) * sy;
                m[5]  = (1.0f - 2.0f * (xx + zz)) * sy;
                m[6]  = (2.0f * (yz + wx)) * sy;
                m[7]  = 0.0f;
                m[8]  = (2.0f * (xz + wy)) * sz;
                m[9]  = (2.0f * (yz - wx)) * sz;
                m[10] = (1.0f - 2.0f * (xx + yy)) * sz;
                m[11] = 0.0f;
            } else {
                m[0] = sx; m[1] = 0.0f; m[2] = 0.0f; m[3] = 0.0f;
                m[4] = 0.0f; m[5] = sy; m[6] = 0.0f; m[7] = 0.0f;
                m[8] = 0.0f; m[9] = 0.0f; m[10] = sz; m[11] = 0.0f;
            }
            m[12] = tx; m[13] = ty; m[14] = tz; m[15] = 1.0f;
            cachedComposite.markQ16Dirty();
            if (hasLocalTransform) {
                cachedComposite.postMultiply(localTransform);
            }
            compositeDirty = false;
        }
        return cachedComposite;
    }

    public void getCompositeTransform(Transform transform) {
        transform.set(internalCompositeTransform());
    }

    protected void copyTransformableTo(Transformable dst) {
        dst.setUserID(getUserID());
        dst.setUserObject(getUserObject());
        dst.tx = tx; dst.ty = ty; dst.tz = tz;
        dst.sx = sx; dst.sy = sy; dst.sz = sz;
        dst.qx = qx; dst.qy = qy; dst.qz = qz; dst.qw = qw;
        dst.localTransform.set(localTransform);
        dst.hasLocalTransform = hasLocalTransform;
        dst.compositeDirty = true;
        int tc = getAnimationTrackCount();
        for (int i = 0; i < tc; i++) dst.addAnimationTrack(getAnimationTrack(i));
    }

    private static final float[] TMP_ANIM = new float[4];

    public int animate(int time) {
        int count = getAnimationTrackCount();
        if (count == 0) return 0;
        float[] val = TMP_ANIM;
        for (int i = 0; i < count; i++) {
            AnimationTrack tr = getAnimationTrack(i);
            KeyframeSequence ks = tr.getKeyframeSequence();
            if (ks == null) continue;
            if (!ks.sample(time, tr.getController(), val)) continue;
            int prop = tr.getTargetProperty();
            if (prop == AnimationTrack.TRANSLATION && ks.getComponentCount() >= 3) {
                tx = val[0]; ty = val[1]; tz = val[2];
                compositeDirty = true;
            } else if (prop == AnimationTrack.SCALE) {
                if (ks.getComponentCount() >= 3) {
                    sx = val[0]; sy = val[1]; sz = val[2];
                } else {
                    sx = sy = sz = val[0];
                }
                compositeDirty = true;
            } else if (prop == AnimationTrack.ORIENTATION && ks.getComponentCount() >= 4) {
                setQuatNormalized(val[0], val[1], val[2], val[3]);
            }
        }
        return 0;
    }
}
