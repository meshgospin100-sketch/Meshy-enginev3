package com.meshy.engine;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Context;
import android.content.Intent;
import android.graphics.Color;
import android.graphics.Bitmap;
import android.graphics.BitmapFactory;
import android.widget.Toast;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Gravity;
import android.view.MotionEvent;
import android.text.InputType;
import android.view.View;
import android.view.ViewGroup;
import android.opengl.GLSurfaceView;
import android.widget.Button;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.TextView;

import java.io.File;
import java.io.FileOutputStream;
import java.io.InputStream;
import java.io.IOException;

import javax.microedition.khronos.egl.EGLConfig;
import javax.microedition.khronos.opengles.GL10;

public final class MainActivity extends Activity {
    private static final int REQUEST_IMPORT_GLB = 41;
    private static final int REQUEST_IMPORT_WAV = 42;
    private interface SelectionCallback { void onSelected(String name); }
    private EngineView engineView;
    private TextView selectedObject;
    private LinearLayout toolsPanel;
    private Button playButton;
    private boolean playing;
    private final Handler mainHandler = new Handler(Looper.getMainLooper());

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);

        FrameLayout root = new FrameLayout(this);
        engineView = new EngineView(this, this::onViewportSelection);
        root.addView(engineView, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT));

        LinearLayout topBar = new LinearLayout(this);
        topBar.setOrientation(LinearLayout.HORIZONTAL);
        topBar.setGravity(Gravity.CENTER_VERTICAL);
        topBar.setPadding(dp(8), dp(6), dp(8), dp(6));
        topBar.setBackgroundColor(0xE61A2432);

        TextView title = new TextView(this);
        title.setText("MESHY ENGINE V3");
        title.setTextColor(Color.WHITE);
        title.setTextSize(13);
        title.setTypeface(null, android.graphics.Typeface.BOLD);
        topBar.addView(title, new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.0f));

        addButton(topBar, "+ Cube", () -> queueNative(NativeBridge::nativeAddCube, true));
        addButton(topBar, "Import GLB", this::chooseGlbFile);
        addButton(topBar, "Import WAV", this::chooseWavFile);
        addButton(topBar, "Script", this::showScriptEditor);
        addButton(topBar, "Stop Audio", () -> queueNative(NativeBridge::nativeStopAudio, false));
        addButton(topBar, "Terrain", () -> queueNative(NativeBridge::nativeCreateTerrain, true));
        addButton(topBar, "Undo", () -> queueNative(NativeBridge::nativeUndo, true));
        addButton(topBar, "Redo", () -> queueNative(NativeBridge::nativeRedo, true));
        playButton = addButton(topBar, "Play", () -> {
            final boolean nextState = !playing;
            playing = nextState;
            queueNative(() -> NativeBridge.nativeSetPlaying(nextState), false);
            playButton.setText(nextState ? "Stop" : "Play");
        });
        addButton(topBar, "More", () -> {
            toolsPanel.setVisibility(toolsPanel.getVisibility() == View.VISIBLE
                    ? View.GONE : View.VISIBLE);
        });

        FrameLayout.LayoutParams topParams = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT,
                Gravity.TOP);
        root.addView(topBar, topParams);

        toolsPanel = new LinearLayout(this);
        toolsPanel.setOrientation(LinearLayout.VERTICAL);
        toolsPanel.setPadding(dp(8), dp(8), dp(8), dp(8));
        toolsPanel.setBackgroundColor(0xE61A2432);
        selectedObject = new TextView(this);
        selectedObject.setText("Selected: loading");
        selectedObject.setTextColor(Color.WHITE);
        selectedObject.setTextSize(12);
        selectedObject.setMaxWidth(dp(150));
        toolsPanel.addView(selectedObject, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        addButton(toolsPanel, "Select next", () ->
                queueNative(NativeBridge::nativeSelectNext, true));
        addSectionLabel(toolsPanel, "MOVE");
        addButton(toolsPanel, "X -", () -> move(-0.25f, 0, 0));
        addButton(toolsPanel, "X +", () -> move(0.25f, 0, 0));
        addButton(toolsPanel, "Y -", () -> move(0, -0.25f, 0));
        addButton(toolsPanel, "Y +", () -> move(0, 0.25f, 0));
        addSectionLabel(toolsPanel, "ROTATE");
        addButton(toolsPanel, "Rotate Y -", () -> rotate(0, -10, 0));
        addButton(toolsPanel, "Rotate Y +", () -> rotate(0, 10, 0));
        addSectionLabel(toolsPanel, "SCALE");
        addButton(toolsPanel, "Scale down", () -> scale(0.9f));
        addButton(toolsPanel, "Scale up", () -> scale(1.1f));
        addSectionLabel(toolsPanel, "TERRAIN SCULPT");
        addButton(toolsPanel, "Raise", () -> terrainBrush(0));
        addButton(toolsPanel, "Lower", () -> terrainBrush(1));
        addButton(toolsPanel, "Smooth", () -> terrainBrush(2));
        addButton(toolsPanel, "Flatten", () -> terrainBrush(3));

        FrameLayout.LayoutParams toolsParams = new FrameLayout.LayoutParams(
                dp(166), ViewGroup.LayoutParams.WRAP_CONTENT,
                Gravity.RIGHT | Gravity.CENTER_VERTICAL);
        toolsParams.setMargins(0, dp(66), dp(8), dp(8));
        root.addView(toolsPanel, toolsParams);

        TextView hint = new TextView(this);
        hint.setText("Select an object, then use More to move, rotate or scale it.");
        hint.setTextColor(0xFFEAF0F7);
        hint.setTextSize(11);
        hint.setPadding(dp(10), dp(7), dp(10), dp(7));
        hint.setBackgroundColor(0xB31A2432);
        FrameLayout.LayoutParams hintParams = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT,
                Gravity.BOTTOM | Gravity.LEFT);
        hintParams.setMargins(dp(8), 0, dp(8), dp(8));
        root.addView(hint, hintParams);

        setContentView(root);
    }



    public static int[] decodeImageToArgb(byte[] encoded) {
        if (encoded == null || encoded.length == 0) return null;
        Bitmap bitmap = BitmapFactory.decodeByteArray(encoded, 0, encoded.length);
        if (bitmap == null) return null;
        int width = bitmap.getWidth();
        int height = bitmap.getHeight();
        long count = (long) width * height;
        if (width <= 0 || height <= 0 || count > 16L * 1024L * 1024L) {
            bitmap.recycle();
            return null;
        }
        int[] result = new int[(int) count + 2];
        result[0] = width;
        result[1] = height;
        bitmap.getPixels(result, 2, width, 0, 0, width, height);
        bitmap.recycle();
        return result;
    }


    private void showScriptEditor() {
        EditText source = new EditText(this);
        source.setGravity(Gravity.TOP | Gravity.LEFT);
        source.setMinLines(5);
        source.setMaxLines(10);
        source.setTextSize(13);
        source.setInputType(InputType.TYPE_CLASS_TEXT |
                InputType.TYPE_TEXT_FLAG_MULTI_LINE |
                InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        source.setText("translate 0 1 0\nwait 0.5\ntranslate 0 -1 0\nhalt");
        int padding = dp(12);
        source.setPadding(padding, padding, padding, padding);
        new AlertDialog.Builder(this)
                .setTitle("Meshy Script")
                .setMessage("Commands: translate x y z, set_position x y z, " +
                        "set_rotation x y z, set_scale x y z, wait seconds, halt")
                .setView(source)
                .setNegativeButton("Cancel", null)
                .setPositiveButton("Compile & Run", (dialog, which) -> {
                    final String script = source.getText().toString();
                    if (engineView == null) return;
                    engineView.queueEvent(() -> {
                        final String result = NativeBridge.nativeRunScript(script);
                        mainHandler.post(() -> {
                            Toast.makeText(MainActivity.this, result, Toast.LENGTH_LONG).show();
                            if (result.startsWith("Script compiled")) {
                                playing = true;
                                if (playButton != null) playButton.setText("Stop");
                            }
                        });
                    });
                })
                .show();
    }

    private void chooseWavFile() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("audio/*");
        intent.putExtra(Intent.EXTRA_MIME_TYPES,
                new String[]{"audio/wav", "audio/x-wav", "audio/wave"});
        startActivityForResult(Intent.createChooser(intent, "Select a WAV audio file"),
                REQUEST_IMPORT_WAV);
    }

    private void chooseGlbFile() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        intent.putExtra(Intent.EXTRA_MIME_TYPES,
                new String[]{"model/gltf-binary", "application/octet-stream"});
        startActivityForResult(Intent.createChooser(intent, "Select a GLB model"),
                REQUEST_IMPORT_GLB);
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if ((requestCode != REQUEST_IMPORT_GLB && requestCode != REQUEST_IMPORT_WAV) ||
                resultCode != RESULT_OK || data == null || data.getData() == null) return;
        final boolean audioRequest = requestCode == REQUEST_IMPORT_WAV;

        File cachedFile = new File(getCacheDir(),
                "meshy-import-" + System.currentTimeMillis() + (audioRequest ? ".wav" : ".glb"));
        try (InputStream input = getContentResolver().openInputStream(data.getData());
             FileOutputStream output = new FileOutputStream(cachedFile)) {
            if (input == null) throw new IOException("Could not open the selected file");
            byte[] buffer = new byte[16 * 1024];
            int read;
            while ((read = input.read(buffer)) != -1) output.write(buffer, 0, read);
        } catch (IOException exception) {
            cachedFile.delete();
            Toast.makeText(this, "Import file copy failed: " + exception.getMessage(),
                    Toast.LENGTH_LONG).show();
            return;
        }

        if (engineView == null) {
            cachedFile.delete();
            return;
        }
        engineView.queueEvent(() -> {
            final String result = audioRequest
                    ? NativeBridge.nativePlayWav(cachedFile.getAbsolutePath())
                    : NativeBridge.nativeImportGlb(cachedFile.getAbsolutePath());
            cachedFile.delete();
            final String selected = NativeBridge.nativeSelectedName();
            mainHandler.post(() -> {
                if (selectedObject != null) selectedObject.setText("Selected: " + selected);
                Toast.makeText(MainActivity.this, result, Toast.LENGTH_LONG).show();
            });
        });
    }

    private void terrainBrush(int brush) {
        queueNative(() -> {
            if (!NativeBridge.nativeTerrainBrush(brush, 16.0f, 16.0f,
                    5.0f, 0.35f, 0.0f)) {
                mainHandler.post(() -> Toast.makeText(this,
                        "Create Terrain before sculpting.", Toast.LENGTH_SHORT).show());
            }
        }, false);
    }

    private void move(float x, float y, float z) {
        queueNative(() -> NativeBridge.nativeMoveSelected(x, y, z), true);
    }

    private void rotate(float x, float y, float z) {
        queueNative(() -> NativeBridge.nativeRotateSelected(x, y, z), true);
    }

    private void scale(float factor) {
        queueNative(() -> NativeBridge.nativeScaleSelected(factor, factor, factor), true);
    }

    private void onViewportSelection(String name) {
        if (selectedObject != null) selectedObject.setText("Selected: " + name);
    }

    private void queueNative(Runnable operation, boolean refreshSelection) {
        if (engineView == null) return;
        engineView.queueEvent(() -> {
            operation.run();
            if (refreshSelection) {
                String name = NativeBridge.nativeSelectedName();
                mainHandler.post(() -> {
                    if (selectedObject != null) selectedObject.setText("Selected: " + name);
                });
            }
        });
    }

    private Button addButton(LinearLayout parent, String label, Runnable action) {
        Button button = new Button(this);
        button.setText(label);
        button.setTextSize(11);
        button.setAllCaps(false);
        button.setTextColor(Color.WHITE);
        button.setMinHeight(dp(38));
        button.setMinimumHeight(dp(38));
        button.setPadding(dp(7), 0, dp(7), 0);
        button.setBackgroundTintList(android.content.res.ColorStateList.valueOf(0xFF33475E));
        button.setOnClickListener(view -> action.run());
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, dp(38));
        params.setMargins(dp(2), dp(2), dp(2), dp(2));
        parent.addView(button, params);
        return button;
    }

    private void addSectionLabel(LinearLayout parent, String text) {
        TextView label = new TextView(this);
        label.setText(text);
        label.setTextColor(0xFF9DB5CF);
        label.setTextSize(10);
        label.setPadding(dp(3), dp(4), dp(3), 0);
        parent.addView(label);
    }

    private int dp(float value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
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
        private final SelectionCallback selectionCallback;

        EngineView(Context context, SelectionCallback selectionCallback) {
            super(context);
            this.selectionCallback = selectionCallback;
            setEGLContextClientVersion(2);
            setPreserveEGLContextOnPause(true);
            setRenderer(new EngineRenderer());
            setRenderMode(GLSurfaceView.RENDERMODE_CONTINUOUSLY);
        }

        @Override
        public boolean onTouchEvent(MotionEvent event) {
            if (event.getActionMasked() == MotionEvent.ACTION_UP) {
                final float x = event.getX();
                final float y = event.getY();
                final int width = getWidth();
                final int height = getHeight();
                queueEvent(() -> {
                    NativeBridge.nativeTouch(x, y, width, height);
                    final String name = NativeBridge.nativeSelectedName();
                    post(() -> selectionCallback.onSelected(name));
                });
            }
            return true;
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
