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
import android.view.ViewConfiguration;
import android.text.InputType;
import android.view.View;
import android.view.ViewGroup;
import android.opengl.GLSurfaceView;
import android.widget.Button;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.HorizontalScrollView;
import android.widget.ScrollView;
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
    private TextView inspectorDetails;
    private LinearLayout hierarchyPanel;
    private LinearLayout toolsPanel;
    private Button playButton;
    private boolean playing;
    private boolean terrainSculpting;
    private boolean roadEditing;
    private int activeTerrainBrush;
    private float terrainBrushRadius = 3.0f;
    private float terrainBrushStrength = 0.18f;
    private final Handler mainHandler = new Handler(Looper.getMainLooper());

    @Override
    protected void onCreate(Bundle state) {
        super.onCreate(state);

        FrameLayout root = new FrameLayout(this);
        engineView = new EngineView(this, this::onViewportSelection);
        root.addView(engineView, new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT,
                ViewGroup.LayoutParams.MATCH_PARENT));

        final ScrollView toolsScroll = new ScrollView(this);

        // Compact editor toolbar: actions scroll horizontally instead of covering
        // the viewport or being pushed off-screen on a phone.
        LinearLayout topBar = new LinearLayout(this);
        topBar.setOrientation(LinearLayout.HORIZONTAL);
        topBar.setGravity(Gravity.CENTER_VERTICAL);
        topBar.setPadding(dp(8), dp(5), dp(8), dp(5));
        topBar.setBackgroundColor(0xF0121B28);

        HorizontalScrollView actionScroll = new HorizontalScrollView(this);
        actionScroll.setHorizontalScrollBarEnabled(false);
        actionScroll.setFillViewport(false);
        LinearLayout actions = new LinearLayout(this);
        actions.setOrientation(LinearLayout.HORIZONTAL);
        actions.setGravity(Gravity.CENTER_VERTICAL);
        TextView title = new TextView(this);
        title.setText("MESHY  /  LEVEL");
        title.setTextColor(0xFFF4F7FC);
        title.setTextSize(12);
        title.setTypeface(null, android.graphics.Typeface.BOLD);
        title.setPadding(dp(8), 0, dp(12), 0);
        actions.addView(title, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, dp(42)));
        addButton(actions, "+ Cube", () -> queueNative(NativeBridge::nativeAddCube, true));
        addButton(actions, "+ Character", () -> queueNative(NativeBridge::nativeAddCharacter, true));
        addButton(actions, "+ Vehicle", () -> queueNative(NativeBridge::nativeAddVehicle, true));
        addButton(actions, "+ Prop", () -> queueNative(NativeBridge::nativeAddProp, true));
        addButton(actions, "Import GLB", this::chooseGlbFile);
        addButton(actions, "Import WAV", this::chooseWavFile);
        addButton(actions, "Script", this::showScriptEditor);
        addButton(actions, "Bind Event", this::showScriptEventEditor);
        addButton(actions, "Fire Event", this::showFireScriptEventDialog);
        addButton(actions, "Stop Audio", () -> queueNative(NativeBridge::nativeStopAudio, false));
        addButton(actions, "Terrain", () -> queueNative(NativeBridge::nativeCreateTerrain, true));
        addButton(actions, "Road", this::startRoadDrawing);
        addButton(actions, "Undo", () -> queueNative(NativeBridge::nativeUndo, true));
        addButton(actions, "Redo", () -> queueNative(NativeBridge::nativeRedo, true));
        actionScroll.addView(actions);
        topBar.addView(actionScroll, new LinearLayout.LayoutParams(
                0, ViewGroup.LayoutParams.WRAP_CONTENT, 1.0f));

        playButton = addButton(topBar, "Play", () -> {
            final boolean nextState = !playing;
            playing = nextState;
            queueNative(() -> NativeBridge.nativeSetPlaying(nextState), false);
            playButton.setText(nextState ? "Stop" : "Play");
        });
        addButton(topBar, "More", () -> {
            toolsScroll.setVisibility(toolsScroll.getVisibility() == View.VISIBLE
                    ? View.GONE : View.VISIBLE);
        });

        FrameLayout.LayoutParams topParams = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, dp(54), Gravity.TOP);
        root.addView(topBar, topParams);

        toolsScroll.setFillViewport(true);
        toolsScroll.setVerticalScrollBarEnabled(false);
        toolsPanel = new LinearLayout(this);
        toolsPanel.setOrientation(LinearLayout.VERTICAL);
        toolsPanel.setPadding(dp(10), dp(10), dp(10), dp(10));
        toolsPanel.setBackgroundColor(0xF0182433);
        selectedObject = new TextView(this);
        selectedObject.setText("OUTLINER  /  No object selected");
        selectedObject.setTextColor(0xFFF4F7FC);
        selectedObject.setTextSize(13);
        selectedObject.setPadding(dp(4), dp(8), dp(4), dp(10));
        toolsPanel.addView(selectedObject, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        inspectorDetails = new TextView(this);
        inspectorDetails.setText("Inspector: select an object");
        inspectorDetails.setTextColor(0xFFD8E2EF);
        inspectorDetails.setTextSize(11);
        toolsPanel.addView(inspectorDetails);
        addSectionLabel(toolsPanel, "WORLD OUTLINER");
        hierarchyPanel = new LinearLayout(this);
        hierarchyPanel.setOrientation(LinearLayout.VERTICAL);
        toolsPanel.addView(hierarchyPanel);
        addButton(toolsPanel, "Refresh hierarchy", this::refreshOutliner);
        addButton(toolsPanel, "Refresh inspector", this::refreshInspector);
        addSectionLabel(toolsPanel, "GIZMO MODE");
        addButton(toolsPanel, "Move", () -> setGizmo(0,0));
        addButton(toolsPanel, "Rotate", () -> setGizmo(1,0));
        addButton(toolsPanel, "Scale", () -> setGizmo(2,0));
        addSectionLabel(toolsPanel, "GIZMO CONSTRAINT");
        addButton(toolsPanel, "Axis X", () -> setGizmo(-1,0));
        addButton(toolsPanel, "Axis Y", () -> setGizmo(-1,1));
        addButton(toolsPanel, "Axis Z", () -> setGizmo(-1,2));
        addButton(toolsPanel, "Plane XY", () -> setGizmo(-1,3));
        addButton(toolsPanel, "Plane XZ", () -> setGizmo(-1,4));
        addButton(toolsPanel, "Plane YZ", () -> setGizmo(-1,5));
        addSectionLabel(toolsPanel, "PLAY MODE  /  CHARACTER CONTROLS");
        addButton(toolsPanel, "Character Forward", () -> queueNative(() -> NativeBridge.nativeSetCharacterInput(0, 1, false, false), false));
        addButton(toolsPanel, "Character Back", () -> queueNative(() -> NativeBridge.nativeSetCharacterInput(0, -1, false, false), false));
        addButton(toolsPanel, "Character Left", () -> queueNative(() -> NativeBridge.nativeSetCharacterInput(-1, 0, false, false), false));
        addButton(toolsPanel, "Character Right", () -> queueNative(() -> NativeBridge.nativeSetCharacterInput(1, 0, false, false), false));
        addButton(toolsPanel, "Character Run", () -> queueNative(() -> NativeBridge.nativeSetCharacterInput(0, 1, false, true), false));
        addButton(toolsPanel, "Character Jump", () -> queueNative(() -> NativeBridge.nativeSetCharacterInput(0, 0, true, false), false));
        addSectionLabel(toolsPanel, "PLAY MODE  /  VEHICLE CONTROLS");
        addButton(toolsPanel, "Vehicle Accelerate", () -> queueNative(() -> NativeBridge.nativeSetVehicleInput(1, 0, 0, 0), false));
        addButton(toolsPanel, "Vehicle Brake", () -> queueNative(() -> NativeBridge.nativeSetVehicleInput(0, 1, 0, 0), false));
        addButton(toolsPanel, "Vehicle Steer Left", () -> queueNative(() -> NativeBridge.nativeSetVehicleInput(0.4f, 0, -1, 0), false));
        addButton(toolsPanel, "Vehicle Steer Right", () -> queueNative(() -> NativeBridge.nativeSetVehicleInput(0.4f, 0, 1, 0), false));
        addButton(toolsPanel, "Vehicle Handbrake", () -> queueNative(() -> NativeBridge.nativeSetVehicleInput(0, 0, 0, 1), false));
        addButton(toolsPanel, "Release Gameplay Controls", () -> queueNative(() -> {
            NativeBridge.nativeSetCharacterInput(0, 0, false, false);
            NativeBridge.nativeSetVehicleInput(0, 0, 0, 0);
        }, false));
        addSectionLabel(toolsPanel, "SELECTION");
        addButton(toolsPanel, "Select next object", () ->
                queueNative(NativeBridge::nativeSelectNext, true));
        addSectionLabel(toolsPanel, "TRANSFORM  /  MOVE");
        addButton(toolsPanel, "X -", () -> move(-0.25f, 0, 0));
        addButton(toolsPanel, "X +", () -> move(0.25f, 0, 0));
        addButton(toolsPanel, "Y -", () -> move(0, -0.25f, 0));
        addButton(toolsPanel, "Y +", () -> move(0, 0.25f, 0));
        addButton(toolsPanel, "Z -", () -> move(0, 0, -0.25f));
        addButton(toolsPanel, "Z +", () -> move(0, 0, 0.25f));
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
        addButton(toolsPanel, "Ramp", () -> terrainBrush(4));
        addButton(toolsPanel, "Terrace", () -> terrainBrush(5));
        addButton(toolsPanel, "Hydraulic Erosion", () -> terrainBrush(6));
        addButton(toolsPanel, "Thermal Erosion", () -> terrainBrush(7));
        addButton(toolsPanel, "Weathering", () -> terrainBrush(8));
        addButton(toolsPanel, "Noise", () -> terrainBrush(9));
        addButton(toolsPanel, "Ridge", () -> terrainBrush(10));
        addButton(toolsPanel, "Valley", () -> terrainBrush(11));
        addButton(toolsPanel, "Slope", () -> terrainBrush(12));
        addButton(toolsPanel, "Brush size -", () -> terrainBrushRadius = Math.max(0.5f, terrainBrushRadius - 0.5f));
        addButton(toolsPanel, "Brush size +", () -> terrainBrushRadius = Math.min(12.0f, terrainBrushRadius + 0.5f));
        addButton(toolsPanel, "Strength -", () -> terrainBrushStrength = Math.max(0.02f, terrainBrushStrength - 0.02f));
        addButton(toolsPanel, "Strength +", () -> terrainBrushStrength = Math.min(1.0f, terrainBrushStrength + 0.02f));
        addButton(toolsPanel, "Exit Sculpt", () -> terrainSculpting = false);
        addSectionLabel(toolsPanel, "ROAD NETWORK BUILDER");
        addButton(toolsPanel, "Start Road", this::startRoadDrawing);
        addButton(toolsPanel, "Finish Road", this::finishRoadDrawing);
        addButton(toolsPanel, "Cancel Road", () -> { roadEditing = false; queueNative(NativeBridge::nativeRoadCancel, false); });
        addButton(toolsPanel, "Local Road", () -> setRoadStyle(0, 0));
        addButton(toolsPanel, "Arterial Road", () -> setRoadStyle(1, 0));
        addButton(toolsPanel, "Highway", () -> setRoadStyle(2, 0));
        addButton(toolsPanel, "Alley", () -> setRoadStyle(3, 0));
        addButton(toolsPanel, "Pedestrian Path", () -> setRoadStyle(4, 0));
        addButton(toolsPanel, "Bridge Structure", () -> setRoadStyle(-1, 1));
        addButton(toolsPanel, "Tunnel Structure", () -> setRoadStyle(-1, 2));
        addButton(toolsPanel, "Ground Structure", () -> setRoadStyle(-1, 0));
        toolsScroll.addView(toolsPanel);
        FrameLayout.LayoutParams toolsParams = new FrameLayout.LayoutParams(
                dp(204), ViewGroup.LayoutParams.MATCH_PARENT,
                Gravity.RIGHT | Gravity.TOP);
        toolsParams.setMargins(0, dp(62), dp(8), dp(8));
        root.addView(toolsScroll, toolsParams);
        toolsScroll.setVisibility(View.GONE);
        toolsScroll.setVisibility(View.GONE);

        TextView hint = new TextView(this);
        hint.setText("DRAG: orbit   •   TWO FINGERS: pan / zoom   •   TAP: select");
        hint.setTextColor(0xFFEAF0F7);
        hint.setTextSize(10);
        hint.setTypeface(null, android.graphics.Typeface.BOLD);
        hint.setPadding(dp(10), dp(7), dp(10), dp(7));
        hint.setBackgroundColor(0xB31A2432);
        FrameLayout.LayoutParams hintParams = new FrameLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT,
                Gravity.BOTTOM | Gravity.LEFT);
        hintParams.setMargins(dp(8), 0, dp(8), dp(8));
        root.addView(hint, hintParams);

        setContentView(root);
        refreshOutliner();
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
                .setMessage("Transforms: translate/set_position/set_rotation/set_scale x y z. " +
                        "Registers: set r0 value, move r0 r1, add r0 r1 r2, mul r0 r1 r2, sin r0 r1. " +
                        "Flow: if_less r0 r1 label, jump label, label:, wait seconds, halt. " +
                        "Use *_regs commands to transform from registers.")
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


    private void showScriptEventEditor() {
        LinearLayout form = new LinearLayout(this);
        form.setOrientation(LinearLayout.VERTICAL);
        int padding = dp(12);
        form.setPadding(padding, padding, padding, padding);

        EditText eventName = new EditText(this);
        eventName.setSingleLine(true);
        eventName.setHint("Event name, e.g. interact");
        form.addView(eventName);

        EditText source = new EditText(this);
        source.setGravity(Gravity.TOP | Gravity.LEFT);
        source.setMinLines(5);
        source.setMaxLines(9);
        source.setTextSize(13);
        source.setInputType(InputType.TYPE_CLASS_TEXT |
                InputType.TYPE_TEXT_FLAG_MULTI_LINE |
                InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        source.setText("translate 0 1 0\nhalt");
        form.addView(source);

        new AlertDialog.Builder(this)
                .setTitle("Bind Gameplay Event")
                .setMessage("Attach a script to the selected object. Dispatch this event from gameplay code.")
                .setView(form)
                .setNegativeButton("Cancel", null)
                .setPositiveButton("Compile & Bind", (dialog, which) -> {
                    final String name = eventName.getText().toString().trim();
                    final String script = source.getText().toString();
                    if (engineView == null) return;
                    engineView.queueEvent(() -> {
                        final String result = NativeBridge.nativeBindScriptEvent(name, script);
                        mainHandler.post(() -> {
                            Toast.makeText(MainActivity.this, result, Toast.LENGTH_LONG).show();
                            if (result.startsWith("Event '")) {
                                playing = true;
                                if (playButton != null) playButton.setText("Stop");
                            }
                        });
                    });
                })
                .show();
    }


    private void showFireScriptEventDialog() {
        EditText eventName = new EditText(this);
        eventName.setSingleLine(true);
        eventName.setHint("Event name, e.g. interact");
        new AlertDialog.Builder(this)
                .setTitle("Dispatch Gameplay Event")
                .setMessage("Run the bound event scripts on their attached objects.")
                .setView(eventName)
                .setNegativeButton("Cancel", null)
                .setPositiveButton("Fire", (dialog, which) -> {
                    final String name = eventName.getText().toString().trim();
                    if (engineView == null) return;
                    engineView.queueEvent(() -> {
                        final String result = NativeBridge.nativeDispatchScriptEvent(name);
                        mainHandler.post(() -> {
                            Toast.makeText(MainActivity.this, result, Toast.LENGTH_LONG).show();
                            if (result.startsWith("Dispatched")) {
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
                refreshInspector();
                refreshOutliner();
                Toast.makeText(MainActivity.this, result, Toast.LENGTH_LONG).show();
            });
        });
    }

    private void startRoadDrawing() {
        terrainSculpting = false;
        roadEditing = true;
        queueNative(NativeBridge::nativeRoadBegin, false);
        Toast.makeText(this, "Road editor: tap the viewport to place points, then Finish Road.",
                Toast.LENGTH_LONG).show();
    }

    private void finishRoadDrawing() {
        roadEditing = false;
        if (engineView == null) return;
        engineView.queueEvent(() -> {
            final String result = NativeBridge.nativeRoadFinish();
            mainHandler.post(() -> Toast.makeText(MainActivity.this, result, Toast.LENGTH_LONG).show());
        });
    }

    private void setRoadStyle(int kind, int structure) {
        queueNative(() -> NativeBridge.nativeRoadSetStyle(kind, structure), false);
        Toast.makeText(this, "Road style updated", Toast.LENGTH_SHORT).show();
    }

    private void terrainBrush(int brush) {
        activeTerrainBrush = brush;
        terrainSculpting = true;
        Toast.makeText(this, "Sculpt tool selected. Drag directly on the terrain.",
                Toast.LENGTH_SHORT).show();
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
        refreshInspector();
    }

    private int gizmoMode = 0;
    private int gizmoConstraint = 0;
    private void setGizmo(int mode, int constraint) {
        if (mode >= 0) gizmoMode = mode;
        if (constraint >= 0) gizmoConstraint = constraint;
        queueNative(() -> NativeBridge.nativeSetGizmo(gizmoMode, gizmoConstraint), false);
    }

    private void refreshInspector() {
        if (engineView == null) return;
        engineView.queueEvent(() -> {
            final String details = NativeBridge.nativeSelectedDetails();
            mainHandler.post(() -> { if (inspectorDetails != null) inspectorDetails.setText(details); });
        });
    }

    private void refreshOutliner() {
        if (engineView == null || hierarchyPanel == null) return;
        engineView.queueEvent(() -> {
            final int count = NativeBridge.nativeSceneObjectCount();
            final String[] names = new String[count];
            final int[] parents = new int[count];
            for (int i=0;i<count;i++) {
                names[i]=NativeBridge.nativeSceneObjectName(i);
                parents[i]=NativeBridge.nativeSceneObjectParentIndex(i);
            }
            mainHandler.post(() -> {
                if (hierarchyPanel == null) return;
                hierarchyPanel.removeAllViews();
                for (int i=0;i<names.length;i++) {
                    final int index=i;
                    TextView item=new TextView(this);
                    item.setText((parents[i]>=0 ? "   > " : "• ") + names[i]);
                    item.setTextColor(0xFFE8EEF7);
                    item.setTextSize(12);
                    item.setPadding(dp(8),dp(7),dp(4),dp(7));
                    item.setBackgroundColor(0xFF26374A);
                    item.setOnClickListener(v -> queueNative(() -> NativeBridge.nativeSelectObject(index),true));
                    hierarchyPanel.addView(item,new LinearLayout.LayoutParams(
                        ViewGroup.LayoutParams.MATCH_PARENT,ViewGroup.LayoutParams.WRAP_CONTENT));
                }
            });
        });
    }

    private void queueNative(Runnable operation, boolean refreshSelection) {
        if (engineView == null) return;
        engineView.queueEvent(() -> {
            operation.run();
            if (refreshSelection) {
                String name = NativeBridge.nativeSelectedName();
                String details = NativeBridge.nativeSelectedDetails();
                mainHandler.post(() -> {
                    if (selectedObject != null) selectedObject.setText("Selected: " + name);
                    if (inspectorDetails != null) inspectorDetails.setText(details);
                    refreshOutliner();
                });
            }
        });
    }

    private Button addButton(LinearLayout parent, String label, Runnable action) {
        Button button = new Button(this);
        button.setText(label);
        button.setTextSize(10);
        button.setTypeface(null, android.graphics.Typeface.BOLD);
        button.setAllCaps(false);
        button.setTextColor(Color.WHITE);
        button.setMinHeight(dp(40));
        button.setMinimumHeight(dp(40));
        button.setPadding(dp(10), 0, dp(10), 0);
        button.setBackgroundTintList(android.content.res.ColorStateList.valueOf(0xFF344B66));
        button.setOnClickListener(view -> action.run());
        LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.WRAP_CONTENT, dp(40));
        params.setMargins(dp(2), dp(2), dp(2), dp(2));
        parent.addView(button, params);
        return button;
    }

    private void addSectionLabel(LinearLayout parent, String text) {
        TextView label = new TextView(this);
        label.setText(text);
        label.setTextColor(0xFF9DB5CF);
        label.setTextSize(10);
        label.setTypeface(null, android.graphics.Typeface.BOLD);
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

    private final class EngineView extends GLSurfaceView {
        private final SelectionCallback selectionCallback;
        private final float touchSlop;
        private float downX, downY, lastX, lastY, lastSpan;
        private boolean moved;
        private boolean multiTouch;
        private volatile boolean gizmoStartPending;
        private volatile boolean gizmoDragArmed;
        private volatile boolean gestureActive;

        EngineView(Context context, SelectionCallback selectionCallback) {
            super(context);
            this.selectionCallback = selectionCallback;
            touchSlop = ViewConfiguration.get(context).getScaledTouchSlop();
            setEGLContextClientVersion(2);
            setPreserveEGLContextOnPause(true);
            setRenderer(new EngineRenderer());
            setRenderMode(GLSurfaceView.RENDERMODE_CONTINUOUSLY);
        }

        private float span(MotionEvent event) {
            if (event.getPointerCount() < 2) return 0.0f;
            float dx = event.getX(0) - event.getX(1);
            float dy = event.getY(0) - event.getY(1);
            return (float) Math.sqrt(dx * dx + dy * dy);
        }

        @Override
        public boolean onTouchEvent(MotionEvent event) {
            final int action = event.getActionMasked();
            if (action == MotionEvent.ACTION_DOWN) {
                downX = lastX = event.getX();
                downY = lastY = event.getY();
                if (roadEditing) {
                    moved = false;
                    multiTouch = false;
                    return true;
                }
                if (terrainSculpting) {
                    final float sx = event.getX(), sy = event.getY();
                    final int vw = getWidth(), vh = getHeight();
                    queueEvent(() -> NativeBridge.nativeTerrainStroke(activeTerrainBrush,
                            sx, sy, vw, vh, 0, terrainBrushRadius, terrainBrushStrength));
                    moved = false;
                    multiTouch = false;
                    return true;
                }
                moved = false;
                multiTouch = false;
                final float sx=event.getX(), sy=event.getY();
                final int vw=getWidth(), vh=getHeight();
                gestureActive = true;
                gizmoStartPending = true;
                gizmoDragArmed = false;
                queueEvent(() -> {
                    final boolean armed = NativeBridge.nativeBeginGizmoDrag(sx,sy,vw,vh);
                    post(() -> {
                        if (gestureActive) gizmoDragArmed = armed;
                        gizmoStartPending = false;
                    });
                });
                return true;
            }
            if (action == MotionEvent.ACTION_POINTER_DOWN) {
                if (roadEditing) { moved = true; multiTouch = true; return true; }
                if (terrainSculpting) {
                    queueEvent(() -> NativeBridge.nativeTerrainStroke(activeTerrainBrush,
                            0, 0, 1, 1, 2, terrainBrushRadius, terrainBrushStrength));
                }
                gestureActive = false;
                gestureActive = false;
                gizmoStartPending = false;
                gizmoDragArmed = false;
                queueEvent(NativeBridge::nativeEndGizmoDrag);
                multiTouch = true;
                lastX = (event.getX(0) + event.getX(1)) * 0.5f;
                lastY = (event.getY(0) + event.getY(1)) * 0.5f;
                lastSpan = span(event);
                return true;
            }
            if (action == MotionEvent.ACTION_MOVE) {
                if (roadEditing) {
                    float x = event.getX(), y = event.getY();
                    if (Math.abs(x-downX) + Math.abs(y-downY) > touchSlop) moved = true;
                    lastX = x; lastY = y;
                    return true;
                }
                if (event.getPointerCount() >= 2) {
                    multiTouch = true;
                    float cx = (event.getX(0) + event.getX(1)) * 0.5f;
                    float cy = (event.getY(0) + event.getY(1)) * 0.5f;
                    float currentSpan = span(event);
                    float panX = (cx - lastX) / Math.max(1.0f, getWidth());
                    float panY = (cy - lastY) / Math.max(1.0f, getHeight());
                    float zoom = lastSpan > 1.0f && currentSpan > 1.0f
                            ? (float) Math.log(currentSpan / lastSpan) : 0.0f;
                    if (Math.abs(cx-lastX) + Math.abs(cy-lastY) > touchSlop ||
                            Math.abs(zoom) > 0.002f) moved = true;
                    lastX = cx;
                    lastY = cy;
                    lastSpan = currentSpan;
                    queueEvent(() -> NativeBridge.nativeCameraGesture(0, 0,
                            panX, panY, zoom));
                } else if (terrainSculpting) {
                    final float x = event.getX();
                    final float y = event.getY();
                    final int vw = getWidth(), vh = getHeight();
                    queueEvent(() -> NativeBridge.nativeTerrainStroke(activeTerrainBrush,
                            x, y, vw, vh, 1, terrainBrushRadius, terrainBrushStrength));
                    if (Math.abs(x-downX) + Math.abs(y-downY) > touchSlop) moved = true;
                    lastX = x;
                    lastY = y;
                } else {
                    float x = event.getX();
                    float y = event.getY();
                    float dx = x - lastX;
                    float dy = y - lastY;
                    if (Math.abs(x-downX) + Math.abs(y-downY) > touchSlop) moved = true;
                    if (!multiTouch && moved && !gizmoStartPending) {
                        if (gizmoDragArmed) {
                            final int vw = getWidth();
                            final int vh = getHeight();
                            queueEvent(() -> NativeBridge.nativeUpdateGizmoDrag(x,y,vw,vh));
                        } else {
                            float orbitX = dx / Math.max(1.0f, getWidth());
                            float orbitY = dy / Math.max(1.0f, getHeight());
                            queueEvent(() -> NativeBridge.nativeCameraGesture(
                                    orbitX, orbitY, 0, 0, 0));
                        }
                    }
                    lastX = x;
                    lastY = y;
                }
                return true;
            }
            if (action == MotionEvent.ACTION_UP) {
                if (roadEditing) {
                    if (!moved && !multiTouch) {
                        final float sx = event.getX(), sy = event.getY();
                        final int vw = getWidth(), vh = getHeight();
                        queueEvent(() -> {
                            final boolean added = NativeBridge.nativeRoadAddPoint(sx, sy, vw, vh);
                            post(() -> Toast.makeText(MainActivity.this,
                                    added ? "Road point added" : "No road point: tap the ground or terrain",
                                    Toast.LENGTH_SHORT).show());
                        });
                    }
                    return true;
                }
                if (terrainSculpting && !multiTouch) {
                    final float sx = event.getX(), sy = event.getY();
                    final int vw = getWidth(), vh = getHeight();
                    queueEvent(() -> NativeBridge.nativeTerrainStroke(activeTerrainBrush,
                            sx, sy, vw, vh, 2, terrainBrushRadius, terrainBrushStrength));
                    moved = false;
                    return true;
                }
                gestureActive = false;
                gizmoStartPending = false;
                gizmoDragArmed = false;
                queueEvent(() -> {
                    NativeBridge.nativeEndGizmoDrag();
                    final String name = NativeBridge.nativeSelectedName();
                    post(() -> selectionCallback.onSelected(name));
                });
                if (!moved && !multiTouch) {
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
            if (action == MotionEvent.ACTION_CANCEL) {
                if (terrainSculpting) {
                    queueEvent(() -> NativeBridge.nativeTerrainStroke(activeTerrainBrush,
                            0, 0, 1, 1, 2, terrainBrushRadius, terrainBrushStrength));
                }
                gizmoStartPending = false;
                gizmoDragArmed = false;
                queueEvent(NativeBridge::nativeEndGizmoDrag);
                moved = false;
                multiTouch = false;
                return true;
            }
            if (action == MotionEvent.ACTION_POINTER_UP) {
                multiTouch = true;
                return true;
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
