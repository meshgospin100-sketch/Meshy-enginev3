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

    public static native void nativeAddCube();
    public static native void nativeAddCharacter();
    public static native void nativeAddVehicle();
    public static native void nativeAddProp();
    public static native void nativeSetCharacterInput(float x, float z, boolean jump, boolean sprint);
    public static native void nativeSetVehicleInput(float throttle, float brake, float steering, float handbrake);
    public static native void nativeCreateTerrain();
    public static native void nativeRoadBegin();
    public static native void nativeRoadCancel();
    public static native void nativeRoadSetStyle(int kind, int structure);
    public static native boolean nativeRoadAddPoint(float screenX, float screenY, int width, int height);
    public static native String nativeRoadFinish();
    public static native boolean nativeTerrainBrush(int brush, float x, float z, float radius, float strength, float flattenHeight);
    public static native boolean nativeTerrainStroke(int brush, float screenX, float screenY, int width, int height, int phase, float radiusWorld, float strength);
    public static native String nativeImportGlb(String absolutePath);
    public static native String nativePlayWav(String absolutePath);
    public static native void nativeStopAudio();
    public static native void nativeSelectNext();
    public static native void nativeTouch(float x, float y, int viewportWidth, int viewportHeight);
    public static native void nativeSetGizmo(int operation, int constraint);
    public static native boolean nativeBeginGizmoDrag(float x, float y, int width, int height);
    public static native void nativeUpdateGizmoDrag(float x, float y, int width, int height);
    public static native void nativeEndGizmoDrag();
    public static native int nativeSceneObjectCount();
    public static native String nativeSceneObjectName(int index);
    public static native int nativeSceneObjectParentIndex(int index);
    public static native void nativeSelectObject(int index);
    public static native String nativeSelectedDetails();
    public static native void nativeCameraGesture(float orbitX, float orbitY, float panX, float panY, float zoomDelta);
    public static native String nativeSelectedName();
    public static native void nativeMoveSelected(float x, float y, float z);
    public static native void nativeRotateSelected(float x, float y, float z);
    public static native void nativeScaleSelected(float x, float y, float z);
    public static native void nativeUndo();
    public static native void nativeRedo();
    public static native void nativeSetPlaying(boolean playing);
    public static native String nativeRunScript(String source);
    public static native String nativeBindScriptEvent(String eventName, String source);
    public static native String nativeDispatchScriptEvent(String eventName);
}
