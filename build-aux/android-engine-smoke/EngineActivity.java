/* SPDX-License-Identifier: GPL-2.0-or-later */
package com.turnkeydsn.icewirecast.diagnostics;

import android.app.Activity;
import android.content.res.AssetManager;
import android.os.Bundle;
import android.util.Log;
import android.view.Gravity;
import android.widget.LinearLayout;
import android.widget.TextView;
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
        LinearLayout view = new LinearLayout(this);
        view.setOrientation(LinearLayout.VERTICAL);
        view.setGravity(Gravity.CENTER_VERTICAL);
        view.setPadding(36, 36, 36, 36);
        view.setBackgroundColor(0xff0b0d10);
        TextView title = new TextView(this);
        title.setText("ICEWIRE Cast Engine Test");
        title.setTextColor(0xfff4f6fa);
        title.setTextSize(28);
        view.addView(title);
        TextView status = new TextView(this);
        status.setText("Checking the native OBS engine…");
        status.setTextIsSelectable(true);
        status.setTextColor(0xffc7d3dc);
        status.setTextSize(19);
        view.addView(status);
        setContentView(view);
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
            final String message = result == null ? "FAIL: no diagnostic result." : result;
            runOnUiThread(() -> {
                if (!isDestroyed())
                    status.setText(message);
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
