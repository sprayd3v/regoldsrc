package com.regoldsrc.regs;

import android.app.AlertDialog;
import android.os.Build;
import android.os.Bundle;
import android.util.Log;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;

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

    /**
     * Edge-to-edge immersive fullscreen. SDLActivity calls setWindowStyle(false)
     * during onCreate (and the launcher passes -windowed), which leaves the
     * status/navigation bars and display cutout resizing the game surface, so
     * the engine only painted a smaller rectangle of the panel. Force the
     * window to cover the entire physical display including cutout areas.
     */
    private void applyFullscreenWindowFlags() {
        Window window = getWindow();
        if (window == null) {
            return;
        }
        window.addFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN
                | WindowManager.LayoutParams.FLAG_LAYOUT_NO_LIMITS
                | WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        // Let the soft keyboard overlay the game instead of resizing the EGL
        // surface (which would restart the fixed-size surface logic mid-game).
        window.setSoftInputMode(WindowManager.LayoutParams.SOFT_INPUT_ADJUST_NOTHING);
        window.clearFlags(WindowManager.LayoutParams.FLAG_FORCE_NOT_FULLSCREEN);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            window.setDecorFitsSystemWindows(false);
        } else {
            window.getDecorView().setSystemUiVisibility(
                    View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                    | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                    | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
        }
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            WindowManager.LayoutParams lp = window.getAttributes();
            lp.layoutInDisplayCutoutMode =
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS;
            window.setAttributes(lp);
        } else if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.P) {
            WindowManager.LayoutParams lp = window.getAttributes();
            lp.layoutInDisplayCutoutMode =
                    WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_SHORT_EDGES;
            window.setAttributes(lp);
        }
    }

    private void applyImmersiveFullscreen() {
        Window window = getWindow();
        if (window == null) {
            return;
        }
        applyFullscreenWindowFlags();
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            WindowInsetsController controller = window.getInsetsController();
            if (controller != null) {
                controller.hide(WindowInsets.Type.statusBars()
                        | WindowInsets.Type.navigationBars()
                        | WindowInsets.Type.displayCutout());
                controller.setSystemBarsBehavior(
                        WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);
            }
        }
        // Legacy immersive flags also keep older Android versions edge-to-edge.
        window.getDecorView().setSystemUiVisibility(
                View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY
                | View.SYSTEM_UI_FLAG_FULLSCREEN
                | View.SYSTEM_UI_FLAG_HIDE_NAVIGATION
                | View.SYSTEM_UI_FLAG_LAYOUT_STABLE
                | View.SYSTEM_UI_FLAG_LAYOUT_FULLSCREEN
                | View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION);
    }

    @Override
    protected void onResume() {
        super.onResume();
        applyImmersiveFullscreen();
    }

    @Override
    public void onWindowFocusChanged(boolean hasFocus) {
        super.onWindowFocusChanged(hasFocus);
        if (hasFocus) {
            applyImmersiveFullscreen();
        }
    }

    @Override
    public void onConfigurationChanged(android.content.res.Configuration newConfig) {
        super.onConfigurationChanged(newConfig);
        applyImmersiveFullscreen();
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        // Apply cutout/fullscreen flags before SDL creates its content view so
        // the very first SurfaceView layout already covers the whole panel.
        applyFullscreenWindowFlags();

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
        applyImmersiveFullscreen();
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
