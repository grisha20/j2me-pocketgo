package javax.bluetooth;

import jar2pocketgo.NativeBridge;

public class LocalDevice {
    private static final DiscoveryAgent AGENT = new DiscoveryAgent();
    private LocalDevice() {}

    public static LocalDevice getLocalDevice() throws BluetoothStateException {
        NativeBridge.logOnce(520, "JSR-82 Bluetooth requested (unavailable on PocketGo)");
        throw new BluetoothStateException("Bluetooth unavailable");
    }
    public static boolean isPowerOn() { return false; }
    public static String getProperty(String property) { return null; }
    public DiscoveryAgent getDiscoveryAgent() { return AGENT; }
    public String getFriendlyName() { return "PocketGo"; }
    public DeviceClass getDeviceClass() { return new DeviceClass(0); }
    public boolean setDiscoverable(int mode) throws BluetoothStateException { return false; }
    public int getDiscoverable() { return DiscoveryAgent.NOT_DISCOVERABLE; }
    public String getBluetoothAddress() { return "000000000000"; }
    public ServiceRecord getRecord(javax.microedition.io.Connection notifier) { return null; }
    public void updateRecord(ServiceRecord srvRecord) throws BluetoothStateException {}
}
