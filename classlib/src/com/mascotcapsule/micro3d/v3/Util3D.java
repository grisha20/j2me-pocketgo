package com.mascotcapsule.micro3d.v3;

public class Util3D {
    private Util3D() {}

    public static int sqrt(int x) {
        if (x <= 0) return 0;
        return (int) Math.sqrt((double) x);
    }

    public static int sin(int a) {
        double rad = a * (2.0 * Math.PI / 4096.0);
        return (int) Math.round(Math.sin(rad) * 4096.0);
    }

    public static int cos(int a) {
        double rad = a * (2.0 * Math.PI / 4096.0);
        return (int) Math.round(Math.cos(rad) * 4096.0);
    }
}
