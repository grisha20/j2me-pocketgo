package jar2pocketgo;

import org.teavm.interop.Address;

public final class Native3DBridge {
    private Native3DBridge() {}

    public static native void bindTarget(int imgHandle, int clearColor, int clearDepth, int bgArgb);

    public static native void drawBackground(int imgHandle, int bgArgb, int modeX, int modeY,
                                             int cropX, int cropY, int cropW, int cropH);

    public static native void setViewport(int x, int y, int w, int h);

    public static native void setCamera(Address projQ16, Address viewQ16);

    public static native void setLight(int ambientRgb, int dirRgb,
                                       int dxQ16, int dyQ16, int dzQ16, int enableLighting);

    public static native int aabbVisible(Address modelQ16, Address boundsQ16);

    public static native void drawTriangles(
        Address modelQ16,
        Address posXyzQ16, int vertexCount,
        Address uvQ16,
        Address colorsArgb,
        Address normsQ14,
        Address indicesU16, int indexCount,
        int texImgHandle,
        int blendMode,
        int cullMode,
        int zTest,
        int zWrite);

    public static native void m3gSkin(
        Address boneMatsQ16, int boneCount,
        Address restPosQ16,
        Address restNormQ14,
        Address vtxStart,
        Address vtxLen,
        Address entryBone,
        Address entryWeightQ16,
        int vCount,
        Address outPosQ16,
        Address outNormQ14);

    public static native void mascotEvalAction(
        int numBones,
        int frameQ16,
        Address boneDesc,
        Address trackData,
        Address outMats412);

    public static native void mascotSkin(
        int numBones,
        Address boneSegVerts,
        Address boneParent,
        Address bindMats412,
        Address actionMats412,
        Address worldMats412,
        int numVerts,
        Address vXyzS16,
        Address nXyzS16,
        Address wXyzS32,
        Address wnXyzS16,
        Address cTriV, int cVertCount, Address cPosQ16, Address cNormsQ14,
        Address tTriV, int tVertCount, Address tPosQ16, Address tNormsQ14);
}
