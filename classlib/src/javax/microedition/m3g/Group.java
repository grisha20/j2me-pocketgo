package javax.microedition.m3g;

import java.util.Vector;

public class Group extends Node {
    private final Vector children = new Vector();

    public void addChild(Node child) {
        if (child != null) {
            child.setParent(this);
            children.addElement(child);
        }
    }

    public void removeChild(Node child) {
        if (child != null && children.removeElement(child)) {
            child.setParent(null);
        }
    }

    public int getChildCount() { return children.size(); }
    public Node getChild(int index) { return (Node) children.elementAt(index); }

    public Object3D duplicate() {
        Group copy = new Group();
        copyTransformableTo(copy);
        copy.setRenderingEnable(isRenderingEnabled());
        copy.setPickingEnable(isPickingEnabled());
        copy.setScope(getScope());
        int n = children.size();
        for (int i = 0; i < n; i++) {
            Node c = (Node) children.elementAt(i);
            if (c != null) {
                Object3D dc = c.duplicate();
                if (dc instanceof Node) copy.addChild((Node) dc);
            }
        }
        return copy;
    }

    public Object3D find(int userID) {
        Object3D r = super.find(userID);
        if (r != null) return r;
        int n = children.size();
        for (int i = 0; i < n; i++) {
            Node c = (Node) children.elementAt(i);
            if (c != null) {
                r = c.find(userID);
                if (r != null) return r;
            }
        }
        return null;
    }

    public int animate(int time) {
        super.animate(time);
        int n = children.size();
        for (int i = 0; i < n; i++) {
            Node c = (Node) children.elementAt(i);
            if (c != null) c.animate(time);
        }
        return 0;
    }

    private static final PickState SCRATCH_PICK = new PickState();
    private static final Transform SCRATCH_LOCAL = new Transform();
    private static final Transform[] PICK_WORLD_STACK = new Transform[16];

    public boolean pick(int scope, float ox, float oy, float oz,
                        float dx, float dy, float dz, RayIntersection ri) {
        if (dx == 0.0f && dy == 0.0f && dz == 0.0f) {
            throw new IllegalArgumentException();
        }
        PickState st = SCRATCH_PICK;
        st.scope = scope;
        st.ox = ox; st.oy = oy; st.oz = oz;
        st.dx = dx; st.dy = dy; st.dz = dz;
        st.bestDist = Float.POSITIVE_INFINITY;
        st.hitNode = null;
        st.hitSubmesh = 0;
        st.nx = 0.0f; st.ny = 0.0f; st.nz = 1.0f;
        st.s0 = 0.0f; st.t0 = 0.0f;
        Transform id = borrowPickXf(0);
        id.setIdentity();
        pickChildren(this, id, 1, st);
        if (st.hitNode != null) {
            if (ri != null) {
                ri.set(st.hitNode, st.bestDist, st.hitSubmesh,
                       ox, oy, oz, dx, dy, dz,
                       st.nx, st.ny, st.nz, st.s0, st.t0);
            }
            return true;
        }
        return false;
    }

    private static Transform borrowPickXf(int depth) {
        if (depth < PICK_WORLD_STACK.length) {
            Transform t = PICK_WORLD_STACK[depth];
            if (t == null) {
                t = new Transform();
                PICK_WORLD_STACK[depth] = t;
            }
            return t;
        }
        return new Transform();
    }

    public boolean pick(int scope, float x, float y, Camera camera, RayIntersection ri) {
        if (camera == null) throw new NullPointerException();
        /* Construct ray from camera center through normalized viewport (x, y) in [0..1] */
        float ndcX = x * 2.0f - 1.0f;
        float ndcY = 1.0f - y * 2.0f;
        Transform proj = SCRATCH_LOCAL;
        proj.setIdentity();
        camera.getProjection(proj);
        float[] pm = proj.internalRaw();
        float fx = (pm[0] != 0.0f) ? (ndcX / pm[0]) : ndcX;
        float fy = (pm[5] != 0.0f) ? (ndcY / pm[5]) : ndcY;
        Transform camXf = borrowPickXf(0);
        camXf.setIdentity();
        camera.getCompositeTransform(camXf);
        float[] cm = camXf.internalRaw();
        float ox = cm[12], oy = cm[13], oz = cm[14];
        float dx = cm[0] * fx + cm[4] * fy - cm[8];
        float dy = cm[1] * fx + cm[5] * fy - cm[9];
        float dz = cm[2] * fx + cm[6] * fy - cm[10];
        return pick(scope, ox, oy, oz, dx, dy, dz, ri);
    }

    private static final class PickState {
        int scope;
        float ox, oy, oz, dx, dy, dz;
        float bestDist;
        Node hitNode;
        int hitSubmesh;
        float nx, ny, nz;
        float s0, t0;
    }

    private static void pickChildren(Group grp, Transform parentXf, int depth, PickState st) {
        int n = grp.getChildCount();
        for (int i = 0; i < n; i++) {
            Node child = grp.getChild(i);
            if (child == null || !child.isPickingEnabled()) continue;
            boolean isGrp = (child instanceof Group);
            boolean isMesh = !isGrp && (child instanceof Mesh) && ((child.getScope() & st.scope) != 0);
            if (!isGrp && !isMesh) continue;

            SCRATCH_LOCAL.setIdentity();
            child.getCompositeTransform(SCRATCH_LOCAL);
            Transform world = borrowPickXf(depth);
            world.set(parentXf);
            world.postMultiply(SCRATCH_LOCAL);
            if (isGrp) {
                pickChildren((Group) child, world, depth + 1, st);
            } else {
                pickMesh((Mesh) child, world, st);
            }
        }
    }

    private static void pickMesh(Mesh mesh, Transform worldXf, PickState st) {
        VertexBuffer vb = mesh.getVertexBuffer();
        if (vb == null) return;
        float[] bounds = vb.getLocalBounds();
        if (bounds == null) return;
        int[] posQ16 = vb.flattenPositionsQ16();
        int vCount = vb.getVertexCount();
        if (posQ16 == null || vCount <= 0) return;

        /* Invert upper-left 3x3 of column-major worldXf once per mesh to transform ray into local space */
        float[] m = worldXf.internalRaw();
        float m00 = m[0], m01 = m[4], m02 = m[8];
        float m10 = m[1], m11 = m[5], m12 = m[9];
        float m20 = m[2], m21 = m[6], m22 = m[10];

        float c00 = m11 * m22 - m12 * m21;
        float c01 = m12 * m20 - m10 * m22;
        float c02 = m10 * m21 - m11 * m20;
        float det3 = m00 * c00 + m01 * c01 + m02 * c02;
        if (det3 > -1e-9f && det3 < 1e-9f) return;
        float invDet3 = 1.0f / det3;

        float i00 = c00 * invDet3;
        float i01 = (m02 * m21 - m01 * m22) * invDet3;
        float i02 = (m01 * m12 - m02 * m11) * invDet3;
        float i10 = c01 * invDet3;
        float i11 = (m00 * m22 - m02 * m20) * invDet3;
        float i12 = (m02 * m10 - m00 * m12) * invDet3;
        float i20 = c02 * invDet3;
        float i21 = (m01 * m20 - m00 * m21) * invDet3;
        float i22 = (m00 * m11 - m01 * m10) * invDet3;

        float rx = st.ox - m[12];
        float ry = st.oy - m[13];
        float rz = st.oz - m[14];
        float lox = i00 * rx + i01 * ry + i02 * rz;
        float loy = i10 * rx + i11 * ry + i12 * rz;
        float loz = i20 * rx + i21 * ry + i22 * rz;
        float ldx = i00 * st.dx + i01 * st.dy + i02 * st.dz;
        float ldy = i10 * st.dx + i11 * st.dy + i12 * st.dz;
        float ldz = i20 * st.dx + i21 * st.dy + i22 * st.dz;

        /* Fast local-space AABB slab rejection before touching any triangles */
        float tMin = 0.0f;
        float tMax = st.bestDist;
        if (ldx > -1e-8f && ldx < 1e-8f) {
            if (lox < bounds[0] || lox > bounds[3]) return;
        } else {
            float inv = 1.0f / ldx;
            float t1 = (bounds[0] - lox) * inv;
            float t2 = (bounds[3] - lox) * inv;
            if (t1 > t2) { float tmp = t1; t1 = t2; t2 = tmp; }
            if (t1 > tMin) tMin = t1;
            if (t2 < tMax) tMax = t2;
            if (tMin > tMax) return;
        }
        if (ldy > -1e-8f && ldy < 1e-8f) {
            if (loy < bounds[1] || loy > bounds[4]) return;
        } else {
            float inv = 1.0f / ldy;
            float t1 = (bounds[1] - loy) * inv;
            float t2 = (bounds[4] - loy) * inv;
            if (t1 > t2) { float tmp = t1; t1 = t2; t2 = tmp; }
            if (t1 > tMin) tMin = t1;
            if (t2 < tMax) tMax = t2;
            if (tMin > tMax) return;
        }
        if (ldz > -1e-8f && ldz < 1e-8f) {
            if (loz < bounds[2] || loz > bounds[5]) return;
        } else {
            float inv = 1.0f / ldz;
            float t1 = (bounds[2] - loz) * inv;
            float t2 = (bounds[5] - loz) * inv;
            if (t1 > t2) { float tmp = t1; t1 = t2; t2 = tmp; }
            if (t1 > tMin) tMin = t1;
            if (t2 < tMax) tMax = t2;
            if (tMin > tMax) return;
        }

        final float invQ16 = 1.0f / 65536.0f;
        int subCount = mesh.getSubmeshCount();
        for (int s = 0; s < subCount; s++) {
            IndexBuffer ib = mesh.getIndexBuffer(s);
            if (ib == null) continue;
            short[] idx = ib.internalTrianglesU16();
            if (idx == null || idx.length < 3) continue;
            for (int i = 0; i + 2 < idx.length; i += 3) {
                int i0 = idx[i] & 0xFFFF;
                int i1 = idx[i + 1] & 0xFFFF;
                int i2 = idx[i + 2] & 0xFFFF;
                if (i0 >= vCount || i1 >= vCount || i2 >= vCount) continue;

                int o0 = i0 * 3, o1 = i1 * 3, o2 = i2 * 3;
                float v0x = posQ16[o0] * invQ16, v0y = posQ16[o0 + 1] * invQ16, v0z = posQ16[o0 + 2] * invQ16;
                float e1x = posQ16[o1] * invQ16 - v0x, e1y = posQ16[o1 + 1] * invQ16 - v0y, e1z = posQ16[o1 + 2] * invQ16 - v0z;
                float e2x = posQ16[o2] * invQ16 - v0x, e2y = posQ16[o2 + 1] * invQ16 - v0y, e2z = posQ16[o2 + 2] * invQ16 - v0z;

                float px = ldy * e2z - ldz * e2y;
                float py = ldz * e2x - ldx * e2z;
                float pz = ldx * e2y - ldy * e2x;
                float det = e1x * px + e1y * py + e1z * pz;
                if (det > -1e-7f && det < 1e-7f) continue;
                float invDet = 1.0f / det;
                float tx = lox - v0x, ty = loy - v0y, tz = loz - v0z;
                float u = (tx * px + ty * py + tz * pz) * invDet;
                if (u < 0.0f || u > 1.0f) continue;
                float qx = ty * e1z - tz * e1y;
                float qy = tz * e1x - tx * e1z;
                float qz = tx * e1y - ty * e1x;
                float v = (ldx * qx + ldy * qy + ldz * qz) * invDet;
                if (v < 0.0f || u + v > 1.0f) continue;
                float dist = (e2x * qx + e2y * qy + e2z * qz) * invDet;
                if (dist >= 0.0f && dist < st.bestDist) {
                    st.bestDist = dist;
                    st.hitNode = mesh;
                    st.hitSubmesh = s;
                    float lnx = e1y * e2z - e1z * e2y;
                    float lny = e1z * e2x - e1x * e2z;
                    float lnz = e1x * e2y - e1y * e2x;
                    float wnx = m00 * lnx + m01 * lny + m02 * lnz;
                    float wny = m10 * lnx + m11 * lny + m12 * lnz;
                    float wnz = m20 * lnx + m21 * lny + m22 * lnz;
                    float nl = (float) Math.sqrt(wnx * wnx + wny * wny + wnz * wnz);
                    if (nl > 1e-6f) { wnx /= nl; wny /= nl; wnz /= nl; }
                    st.nx = wnx; st.ny = wny; st.nz = wnz;
                    st.s0 = u; st.t0 = v;
                }
            }
        }
    }
}
