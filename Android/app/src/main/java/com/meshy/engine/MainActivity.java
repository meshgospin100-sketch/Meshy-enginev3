package com.meshy.engine;

import android.app.Activity;
import android.content.Context;
import android.opengl.GLSurfaceView;
import android.os.Bundle;
import android.view.ViewGroup;

import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

public final class MainActivity extends Activity {
    private EngineView engineView;

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);
        engineView = new EngineView(this);
        setContentView(engineView, new ViewGroup.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT));
    }

    @Override
    protected void onPause() {
        if (engineView != null) engineView.onPause();
        super.onPause();
    }

    @Override
    protected void onResume() {
        super.onResume();
        if (engineView != null) engineView.onResume();
    }

    @Override
    protected void onDestroy() {
        if (engineView != null) {
            engineView.queueEvent(NativeBridge::nativeShutdown);
        }
        super.onDestroy();
    }

    private static final class EngineView extends GLSurfaceView {
        EngineView(Context context) {
            super(context);
            setEGLContextClientVersion(2);
            setPreserveEGLContextOnPause(true);
            setRenderer(new EngineRenderer());
            setRenderMode(GLSurfaceView.RENDERMODE_CONTINUOUSLY);
        }
    }

    private static final class EngineRenderer implements GLSurfaceView.Renderer {
        @Override
        public void onSurfaceCreated(GL10 gl, EGLConfig config) {
            NativeBridge.nativeInit();
        }

        @Override
        public void onSurfaceChanged(GL10 gl, int width, int height) {
            NativeBridge.nativeResize(width, height);
        }

        @Override
        public void onDrawFrame(GL10 gl) {
            NativeBridge.nativeRender();
        }
    }
}
