package jar2pocketgo;

import org.teavm.interop.Address;

public final class NativeBridge {
    private static final boolean[] LOGGED = new boolean[1024];

    private NativeBridge() {}

    public static void logOnce(int id, String msg) {
        if (id >= 0 && id < LOGGED.length) {
            if (LOGGED[id]) return;
            LOGGED[id] = true;
        }
        System.err.println("[j2me:3d] " + msg);
    }

    public static native int cZlibInflate(Address src, int srcLen, Address dst, int dstLen);

    public static native int cImgSetM3gBytes(int imgHandle, int x, int y, int w, int h,
                                             int m3gFormat, Address data, int dataLen);
}
