package javax.microedition.io.file;

import java.util.Enumeration;
import java.util.Vector;

public class FileSystemRegistry {
    private FileSystemRegistry() {}

    public static Enumeration listRoots() {
        Vector v = new Vector();
        v.addElement("SDCard/");
        return v.elements();
    }

    public static boolean addFileSystemListener(FileSystemListener listener) {
        return listener != null;
    }

    public static boolean removeFileSystemListener(FileSystemListener listener) {
        return listener != null;
    }
}
