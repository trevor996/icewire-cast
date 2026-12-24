/* SPDX-License-Identifier: GPL-2.0-or-later */
package com.turnkeydsn.icewirecast.diagnostics;

import android.app.Activity;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.content.res.AssetManager;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;
import android.view.Gravity;
import android.view.WindowInsets;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

public final class EngineActivity extends Activity {
    private static final String TAG = "IWC-NativeEngine";
    private static final String ASSET_ROOT = "libobs";
    private static final ExecutorService WORKER = Executors.newSingleThreadExecutor();

    private static native String runProbe(String root, String module);

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        ScrollView scroll = new ScrollView(this);
        scroll.setBackgroundColor(0xff0b0d10);
        scroll.setFillViewport(true);
        scroll.setOnApplyWindowInsetsListener((window, insets) -> {
            if (Build.VERSION.SDK_INT >= 30) {
                android.graphics.Insets safeArea = insets.getInsets(
                        WindowInsets.Type.systemBars() | WindowInsets.Type.displayCutout());
                window.setPadding(safeArea.left, safeArea.top, safeArea.right, safeArea.bottom);
            }
            return insets;
        });
        LinearLayout view = new LinearLayout(this);
        view.setOrientation(LinearLayout.VERTICAL);
        view.setGravity(Gravity.CENTER_VERTICAL);
        int spacing = Math.round(24 * getResources().getDisplayMetrics().density);
        view.setPadding(spacing, spacing, spacing, spacing);
        TextView title = new TextView(this);
        title.setText("ICEWIRE Cast Engine Test");
        title.setTextColor(0xfff4f6fa);
        title.setTextSize(28);
        title.setPadding(0, 0, 0, spacing);
        view.addView(title);
        TextView status = new TextView(this);
        status.setText("Checking the native OBS engine. This may take a few seconds.");
        status.setTextIsSelectable(true);
        status.setTextColor(0xffc7d3dc);
        status.setTextSize(17);
        view.addView(status);
        Button copy = new Button(this);
        copy.setText("Copy result");
        copy.setEnabled(false);
        copy.setOnClickListener(button -> {
            ClipboardManager clipboard = getSystemService(ClipboardManager.class);
            clipboard.setPrimaryClip(ClipData.newPlainText("ICEWIRE Cast Engine Test", status.getText()));
            if (Build.VERSION.SDK_INT < 33)
                Toast.makeText(this, "Result copied", Toast.LENGTH_SHORT).show();
        });
        LinearLayout.LayoutParams copyLayout = new LinearLayout.LayoutParams(
                LinearLayout.LayoutParams.WRAP_CONTENT, LinearLayout.LayoutParams.WRAP_CONTENT);
        copyLayout.topMargin = spacing;
        view.addView(copy, copyLayout);
        scroll.addView(view);
        setContentView(scroll);
        WORKER.execute(() -> {
            String result;
            try {
                System.loadLibrary("iwc-android-smoke");
                File root = new File(getFilesDir(), "obs-root");
                unpack(getAssets(), ASSET_ROOT, new File(root, "share/libobs"));
                File module = new File(getApplicationInfo().nativeLibraryDir, "libobs-opengl.so");
                result = runProbe(root.getAbsolutePath(), module.getAbsolutePath());
            } catch (IOException | LinkageError error) {
                Log.e(TAG, "Native diagnostics failed", error);
                result = "FAIL: " + error.getMessage();
            }
            final String message = (result == null ? "FAIL: no diagnostic result." : result)
                    + "\n\nEngine test 0.2 · " + Build.MANUFACTURER + " " + Build.MODEL
                    + " · Android " + Build.VERSION.RELEASE;
            runOnUiThread(() -> {
                if (!isDestroyed()) {
                    status.setText(message);
                    copy.setEnabled(true);
                }
            });
        });
    }

    private static void unpack(AssetManager assets, String path, File destination) throws IOException {
        String[] children = assets.list(path);
        if (children != null && children.length > 0) {
            if (!destination.isDirectory() && !destination.mkdirs())
                throw new IOException("Could not create the private OBS asset directory.");
            for (String child : children)
                unpack(assets, path + "/" + child, new File(destination, child));
            return;
        }
        try (InputStream input = assets.open(path); FileOutputStream output = new FileOutputStream(destination)) {
            byte[] buffer = new byte[8192];
            for (int read; (read = input.read(buffer)) != -1;)
                output.write(buffer, 0, read);
        }
    }
}
