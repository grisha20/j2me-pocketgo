package jar2pocketgo;

public final class PakResources {
    private PakResources() {}

    public static byte[] readAllBytes(String name) {
        if (name == null) return null;
        String clean = name.startsWith("/") ? name.substring(1) : name;
        return nanojava.Resources.read(clean);
    }
}
