package javax.bluetooth;

public class UUID {
    private final String value;

    public UUID(long uuidValue) {
        this.value = Long.toHexString(uuidValue);
    }

    public UUID(String uuidValue, boolean shortUUID) {
        if (uuidValue == null) throw new NullPointerException();
        this.value = uuidValue;
    }

    @Override
    public String toString() { return value; }

    @Override
    public boolean equals(Object o) {
        return (o instanceof UUID) && value.equalsIgnoreCase(((UUID) o).value);
    }

    @Override
    public int hashCode() { return value.toLowerCase().hashCode(); }
}
