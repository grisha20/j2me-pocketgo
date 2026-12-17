package javax.bluetooth;

import java.io.IOException;
import javax.microedition.io.Connection;

public class RemoteDevice {
    private final String address;
    protected RemoteDevice(String address) { this.address = address != null ? address : "000000000000"; }
    public final String getBluetoothAddress() { return address; }
    public String getFriendlyName(boolean alwaysAsk) throws IOException { return "PocketGo"; }
    public static RemoteDevice getRemoteDevice(Connection conn) throws IOException { return null; }
    public boolean isTrustedDevice() { return false; }
    public boolean isAuthenticated() { return false; }
    public boolean isAuthorized(Connection conn) throws IOException { return false; }
    public boolean isEncrypted() { return false; }
}
