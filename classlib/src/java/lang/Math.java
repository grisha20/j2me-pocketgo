package java.lang;

public final class Math {
    public static final double E = 2.718281828459045;
    public static final double PI = 3.141592653589793;

    private Math() {
    }

    public static native double sin(double a);

    public static native double cos(double a);

    public static native double tan(double a);

    public static native double sqrt(double a);

    public static native double ceil(double a);

    public static native double floor(double a);

    public static long round(double a) {
        if (a != a) return 0L;
        return (long) floor(a + 0.5);
    }

    public static double atan(double x) {
        if (x != x) return x;
        boolean neg = x < 0.0;
        if (neg) x = -x;
        boolean inv = x > 1.0;
        if (inv) x = 1.0 / x;
        double x2 = x * x;
        double r = x * (1.0 + x2 * (-0.3333314528 + x2 * (0.1999355085 + x2 * (-0.1420889944
                + x2 * (0.1065626393 + x2 * (-0.0752896400 + x2 * (0.0429096138
                + x2 * (-0.0161657367 + x2 * 0.0028662257))))))));
        if (inv) r = (PI * 0.5) - r;
        return neg ? -r : r;
    }

    public static double acos(double x) {
        if (x != x || x < -1.0 || x > 1.0) return 0.0 / 0.0;
        if (x == 1.0) return 0.0;
        if (x == -1.0) return PI;
        return (PI * 0.5) - atan(x / sqrt(1.0 - x * x));
    }

    public static double toRadians(double angdeg) {
        return angdeg / 180.0 * PI;
    }

    public static double toDegrees(double angrad) {
        return angrad * 180.0 / PI;
    }

    public static int abs(int a) {
        return a < 0 ? -a : a;
    }

    public static long abs(long a) {
        return a < 0 ? -a : a;
    }

    public static float abs(float a) {
        return a <= 0.0f ? 0.0f - a : a;
    }

    public static double abs(double a) {
        return a <= 0.0 ? 0.0 - a : a;
    }

    public static int max(int a, int b) {
        return a >= b ? a : b;
    }

    public static long max(long a, long b) {
        return a >= b ? a : b;
    }

    public static float max(float a, float b) {
        if (a != a) {
            return a;
        }
        return a >= b ? a : b;
    }

    public static double max(double a, double b) {
        if (a != a) {
            return a;
        }
        return a >= b ? a : b;
    }

    public static int min(int a, int b) {
        return a <= b ? a : b;
    }

    public static long min(long a, long b) {
        return a <= b ? a : b;
    }

    public static float min(float a, float b) {
        if (a != a) {
            return a;
        }
        return a <= b ? a : b;
    }

    public static double min(double a, double b) {
        if (a != a) {
            return a;
        }
        return a <= b ? a : b;
    }
}
