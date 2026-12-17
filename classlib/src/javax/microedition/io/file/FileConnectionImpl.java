package javax.microedition.io.file;

import java.io.ByteArrayInputStream;
import java.io.ByteArrayOutputStream;
import java.io.DataInputStream;
import java.io.DataOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.Enumeration;
import java.util.Vector;
import javax.microedition.io.Connector;

public final class FileConnectionImpl implements FileConnection {
    private String url;
    private String relPath;
    private final int mode;
    private boolean open = true;

    public FileConnectionImpl(String url, int mode) throws IOException {
        this.mode = mode;
        setUrl(url);
    }

    private void setUrl(String raw) throws IOException {
        String p = raw;
        if (p.startsWith("file://localhost/"))
            p = p.substring("file://localhost/".length());
        else if (p.startsWith("file:///"))
            p = p.substring("file:///".length());
        else if (p.startsWith("file://"))
            p = p.substring("file://".length());
        else if (p.startsWith("file:"))
            p = p.substring("file:".length());
        while (p.startsWith("/")) p = p.substring(1);
        if (p.indexOf("..") >= 0)
            throw new SecurityException("Path traversal blocked: " + raw);
        this.relPath = p;
        this.url = "file:///" + p;
    }

    private void checkOpen() {
        if (!open) throw new ConnectionClosedException();
    }

    private void checkRead() {
        checkOpen();
        if (mode == Connector.WRITE) throw new IllegalModeException();
    }

    private void checkWrite() {
        checkOpen();
        if (mode == Connector.READ) throw new IllegalModeException();
    }

    public boolean isOpen() { return open; }
    public void close() throws IOException { open = false; }

    public InputStream openInputStream() throws IOException {
        checkRead();
        byte[] data = fsReadAll(relPath);
        if (data == null) throw new IOException("Cannot open file: " + url);
        return new ByteArrayInputStream(data);
    }

    public DataInputStream openDataInputStream() throws IOException {
        return new DataInputStream(openInputStream());
    }

    public OutputStream openOutputStream() throws IOException {
        return openOutputStream(0L);
    }

    public OutputStream openOutputStream(final long byteOffset) throws IOException {
        checkWrite();
        if (byteOffset < 0) throw new IllegalArgumentException();
        return new ByteArrayOutputStream() {
            private boolean closed;
            public void flush() throws IOException {
                if (closed) return;
                byte[] b = toByteArray();
                if (!fsWriteAt(relPath, b, 0, b.length, byteOffset))
                    throw new IOException("Write failed: " + url);
            }
            public void close() throws IOException {
                if (!closed) {
                    flush();
                    closed = true;
                }
            }
        };
    }

    public DataOutputStream openDataOutputStream() throws IOException {
        return new DataOutputStream(openOutputStream());
    }

    public long totalSize() { return 64L * 1024L * 1024L; }
    public long availableSize() { return 32L * 1024L * 1024L; }
    public long usedSize() { return 0L; }
    public long directorySize(boolean includeSubDirs) throws IOException { checkRead(); return 0L; }
    public long fileSize() throws IOException { checkRead(); return fsFileSize(relPath); }
    public boolean canRead() { checkOpen(); return exists(); }
    public boolean canWrite() { checkOpen(); return exists(); }
    public boolean isHidden() { checkOpen(); return false; }
    public void setReadable(boolean readable) throws IOException { checkWrite(); }
    public void setWritable(boolean writable) throws IOException { checkWrite(); }
    public void setHidden(boolean hidden) throws IOException { checkWrite(); }

    public Enumeration list() throws IOException {
        return list(null, false);
    }

    public Enumeration list(String filter, boolean includeHidden) throws IOException {
        checkRead();
        String raw = fsList(relPath);
        Vector v = new Vector();
        if (raw != null && raw.length() > 0) {
            int start = 0;
            for (int i = 0; i <= raw.length(); i++) {
                if (i == raw.length() || raw.charAt(i) == '\n') {
                    if (i > start) {
                        String entry = raw.substring(start, i);
                        if (filter == null || filter.equals("*") || entry.indexOf(filter.replace('*', ' ').trim()) >= 0)
                            v.addElement(entry);
                    }
                    start = i + 1;
                }
            }
        }
        return v.elements();
    }

    public void create() throws IOException {
        checkWrite();
        if (!fsCreate(relPath)) throw new IOException("Cannot create: " + url);
    }

    public void mkdir() throws IOException {
        checkWrite();
        if (!fsMkdir(relPath)) throw new IOException("Cannot mkdir: " + url);
    }

    public boolean exists() { checkOpen(); return fsExists(relPath); }
    public boolean isDirectory() { checkOpen(); return fsIsDir(relPath); }

    public void delete() throws IOException {
        checkWrite();
        if (!fsDelete(relPath)) throw new IOException("Cannot delete: " + url);
    }

    public void rename(String newName) throws IOException {
        checkWrite();
        if (newName == null || newName.indexOf('/') >= 0 || newName.indexOf("..") >= 0)
            throw new IllegalArgumentException();
        int slash = relPath.lastIndexOf('/');
        String target = (slash >= 0 ? relPath.substring(0, slash + 1) : "") + newName;
        if (!fsRename(relPath, target)) throw new IOException("Rename failed");
        this.relPath = target;
        this.url = "file:///" + target;
    }

    public void truncate(long byteOffset) throws IOException {
        checkWrite();
        if (byteOffset < 0) throw new IllegalArgumentException();
        byte[] old = fsReadAll(relPath);
        if (old == null) throw new IOException("Not found");
        int n = byteOffset < old.length ? (int) byteOffset : old.length;
        fsWriteAt(relPath, old, 0, n, 0L);
    }

    public void setFileConnection(String fileName) throws IOException {
        checkOpen();
        if (fileName == null) throw new NullPointerException();
        if ("..".equals(fileName)) {
            String p = relPath;
            while (p.endsWith("/")) p = p.substring(0, p.length() - 1);
            int s = p.lastIndexOf('/');
            setUrl("file:///" + (s >= 0 ? p.substring(0, s + 1) : ""));
        } else {
            String base = relPath.endsWith("/") || relPath.length() == 0 ? relPath : (relPath + "/");
            setUrl("file:///" + base + fileName);
        }
    }

    public String getName() {
        String p = relPath;
        if (p.endsWith("/")) p = p.substring(0, p.length() - 1);
        int s = p.lastIndexOf('/');
        return s >= 0 ? p.substring(s + 1) : p;
    }

    public String getPath() {
        int s = relPath.lastIndexOf('/');
        return "/" + (s >= 0 ? relPath.substring(0, s + 1) : "");
    }

    public String getURL() { return url; }
    public long lastModified() { checkRead(); return fsLastMod(relPath); }

    private static native boolean fsExists(String rel);
    private static native boolean fsIsDir(String rel);
    private static native long    fsFileSize(String rel);
    private static native long    fsLastMod(String rel);
    private static native boolean fsCreate(String rel);
    private static native boolean fsMkdir(String rel);
    private static native boolean fsDelete(String rel);
    private static native boolean fsRename(String oldRel, String newRel);
    private static native byte[]  fsReadAll(String rel);
    private static native boolean fsWriteAt(String rel, byte[] data, int off, int len, long fileOff);
    private static native String  fsList(String rel);
}
