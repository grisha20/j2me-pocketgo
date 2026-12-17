package org.teavm.interop;

/**
 * Lightweight zero-copy array reference wrapper so our proven M3G and
 * Mascot Capsule v3 Java shims run directly on Nano-Java's non-moving heap.
 */
public final class Address {
    public final Object ref;
    public static final Address ZERO = new Address(null);

    private Address(Object ref) {
        this.ref = ref;
    }

    public static Address fromInt(int value) {
        return ZERO;
    }

    public static Address ofData(Object arr) {
        return arr == null ? ZERO : new Address(arr);
    }
}
