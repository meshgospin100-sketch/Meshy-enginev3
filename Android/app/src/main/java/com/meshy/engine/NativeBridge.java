package com.meshy.engine;

public final class NativeBridge {
    static {
        System.loadLibrary("meshy_native");
    }

    private NativeBridge() {}

    public static native void nativeInit();
    public static native void nativeResize(int width, int height);
    public static native void nativeRender();
    public static native void nativeShutdown();
}
