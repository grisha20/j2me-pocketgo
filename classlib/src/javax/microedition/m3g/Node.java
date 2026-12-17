package javax.microedition.m3g;

public abstract class Node extends Transformable {
    private Node parent;
    private boolean renderingEnabled = true;
    private boolean pickingEnabled = true;
    private int scope = -1;

    public Node getParent() { return parent; }
    void setParent(Node p) { this.parent = p; }
    public void setRenderingEnable(boolean enable) { this.renderingEnabled = enable; }
    public boolean isRenderingEnabled() { return renderingEnabled; }
    public void setPickingEnable(boolean enable) { this.pickingEnabled = enable; }
    public boolean isPickingEnabled() { return pickingEnabled; }
    public void setScope(int scope) { this.scope = scope; }
    public int getScope() { return scope; }

    public boolean getTransformTo(Node target, Transform transform) {
        if (transform == null) throw new NullPointerException();
        transform.setIdentity();
        if (this == target) return true;
        Node[] path = new Node[32];
        int depth = 0;
        Node cur = this;
        boolean foundTarget = (target == null);
        while (cur != null && depth < path.length) {
            if (cur == target) {
                foundTarget = true;
                break;
            }
            path[depth++] = cur;
            cur = cur.getParent();
        }
        if (foundTarget) {
            for (int i = depth - 1; i >= 0; i--) {
                transform.postMultiply(path[i].internalCompositeTransform());
            }
            return true;
        }
        /* General tree path via root */
        if (depth == 0) return false;
        Transform fromRoot = new Transform();
        for (int i = depth - 1; i >= 0; i--) {
            fromRoot.postMultiply(path[i].internalCompositeTransform());
        }
        Node[] tpath = new Node[32];
        int tdepth = 0;
        Node tcur = target;
        while (tcur != null && tdepth < tpath.length) {
            tpath[tdepth++] = tcur;
            tcur = tcur.getParent();
        }
        Transform targetFromRoot = new Transform();
        for (int i = tdepth - 1; i >= 0; i--) {
            targetFromRoot.postMultiply(tpath[i].internalCompositeTransform());
        }
        if (path[depth - 1].getParent() != tpath[tdepth - 1].getParent()) {
            return false;
        }
        targetFromRoot.invert();
        targetFromRoot.postMultiply(fromRoot);
        transform.set(targetFromRoot);
        return true;
    }
}
