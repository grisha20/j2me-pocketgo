package javax.bluetooth;

import java.io.IOException;

public interface ServiceRecord {
    int NOAUTHENTICATE_NOENCRYPT = 0;
    int AUTHENTICATE_NOENCRYPT   = 1;
    int AUTHENTICATE_ENCRYPT     = 2;

    RemoteDevice getHostDevice();
    String getConnectionURL(int requiredSecurity, boolean mustBeMaster);
    int[] getAttributeIDs();
    boolean populateRecord(int[] attrIDs) throws IOException;
}
