package com.regoldsrc.regs;

import android.app.AlertDialog;
import android.os.Bundle;
import android.util.Log;

import org.libsdl.app.SDLActivity;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;

/**
 * Dedicated SDL host. Keeping native startup out of the launcher Activity means
 * a failed engine init can never take the whole app down with it.
 */
public class EngineActivity extends SDLActivity {
    private static final String TAG = "REGoldSrcEngine";

    public static native void nativeSetGamePath(String path);
    public static native void nativeSetFontPath(String path);
    public static native void nativeSetBoldFontPath(String path);
    public static native void nativeSetNativeLibraryDir(String path);
    public static native void nativeSetConfigPath(String path);
    public static native void nativeSetStartupCommands(String commands);

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        String path = getIntent() == null ? null
                : getIntent().getStringExtra(RegsActivity.EXTRA_GAME_PATH);
        if (path == null || path.trim().isEmpty()) {
            Log.e(TAG, "No game path supplied");
            finish();
            return;
        }

        try {
            System.loadLibrary("SDL2");
            System.loadLibrary("regoldsrc");
        } catch (Throwable t) {
            Log.e(TAG, "Native library load failed", t);
            showErrorAndFinish("Native library load failed: " + t.getMessage());
            return;
        }

        prepareFonts();
        try {
            nativeSetNativeLibraryDir(getApplicationInfo().nativeLibraryDir);
            nativeSetConfigPath(new File(getFilesDir(), "hl.conf").getAbsolutePath());
            nativeSetGamePath(path.trim());
            String commands = getIntent().getStringExtra(RegsActivity.EXTRA_STARTUP_COMMANDS);
            nativeSetStartupCommands(commands == null ? "" : commands);
        } catch (Throwable t) {
            Log.e(TAG, "JNI game path setter failed", t);
            showErrorAndFinish("Could not pass game path to engine: " + t.getMessage());
            return;
        }

        Log.i(TAG, "Starting SDL engine with path: " + path.trim());
        super.onCreate(savedInstanceState);
    }

    @Override
    protected String[] getLibraries() {
        return new String[] { "SDL2", "regoldsrc" };
    }

    private void showErrorAndFinish(String message) {
        new AlertDialog.Builder(this)
                .setTitle("Engine error")
                .setMessage(message)
                .setCancelable(false)
                .setPositiveButton("Close", (d, w) -> finish())
                .show();
    }

    private void prepareFonts() {
        File dir = new File(getFilesDir(), "fonts");
        if (!dir.exists() && !dir.mkdirs()) {
            Log.w(TAG, "Could not create font directory " + dir);
            return;
        }
        copyFont("DejaVuSans.ttf", new File(dir, "DejaVuSans.ttf"), false);
        copyFont("DejaVuSans-Bold.ttf", new File(dir, "DejaVuSans-Bold.ttf"), true);
    }

    private void copyFont(String asset, File dst, boolean bold) {
        InputStream in = null;
        FileOutputStream out = null;
        try {
            in = getAssets().open(asset);
            out = new FileOutputStream(dst);
            byte[] buf = new byte[16384];
            int n;
            while ((n = in.read(buf)) > 0) {
                out.write(buf, 0, n);
            }
            out.flush();
            if (bold) {
                nativeSetBoldFontPath(dst.getAbsolutePath());
            } else {
                nativeSetFontPath(dst.getAbsolutePath());
            }
            Log.i(TAG, "Prepared font " + dst.getAbsolutePath());
        } catch (IOException | UnsatisfiedLinkError e) {
            Log.w(TAG, "Could not prepare font " + asset, e);
        } finally {
            closeQuietly(in);
            closeQuietly(out);
        }
    }

    private static void closeQuietly(java.io.Closeable c) {
        if (c != null) {
            try {
                c.close();
            } catch (IOException ignored) {
            }
        }
    }
}
