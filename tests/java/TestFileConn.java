import java.io.InputStream;
import java.io.OutputStream;
import java.util.Enumeration;
import javax.microedition.io.Connector;
import javax.microedition.io.file.FileConnection;
import javax.microedition.io.file.FileSystemRegistry;

public class TestFileConn {
    public static void main(String[] args) throws Exception {
        System.out.println("fc=" + System.getProperty("microedition.io.file.FileConnection.version"));
        System.out.println("m3g=" + System.getProperty("microedition.m3g.version"));

        Enumeration roots = FileSystemRegistry.listRoots();
        while (roots.hasMoreElements()) {
            System.out.println("root=" + roots.nextElement());
        }

        FileConnection dir = (FileConnection) Connector.open("file:///SDCard/j75test/");
        dir.mkdir();
        System.out.println("dir_exists=" + dir.exists() + " isdir=" + dir.isDirectory());

        FileConnection f = (FileConnection) Connector.open("file:///SDCard/j75test/hello.txt");
        f.create();
        OutputStream os = f.openOutputStream();
        byte[] payload = "PocketGo-JSR75".getBytes();
        os.write(payload);
        os.close();
        System.out.println("size=" + f.fileSize() + " exists=" + f.exists());

        InputStream is = f.openInputStream();
        byte[] buf = new byte[32];
        int n = is.read(buf);
        is.close();
        System.out.println("read=" + new String(buf, 0, n));

        Enumeration entries = dir.list();
        while (entries.hasMoreElements()) {
            System.out.println("entry=" + entries.nextElement());
        }

        f.rename("moved.txt");
        System.out.println("renamed=" + f.getName() + " exists=" + f.exists());

        f.delete();
        System.out.println("after_del=" + f.exists());
        f.close();

        dir.delete();
        System.out.println("dir_after_del=" + dir.exists());
        dir.close();

        boolean blocked = false;
        try {
            FileConnection bad = (FileConnection) Connector.open("file:///SDCard/../../escape.txt");
            bad.exists();
            bad.close();
        } catch (SecurityException se) {
            blocked = true;
        }
        System.out.println("traversal_blocked=" + blocked);
    }
}
