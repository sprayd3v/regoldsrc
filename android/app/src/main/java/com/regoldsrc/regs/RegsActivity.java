package com.regoldsrc.regs;

import android.Manifest;
import android.app.Activity;
import android.app.AlertDialog;
import android.content.ActivityNotFoundException;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.database.Cursor;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.DocumentsContract;
import android.provider.Settings;
import android.text.InputType;
import android.util.Log;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.RandomAccessFile;
import java.util.ArrayList;
import java.util.List;

/**
 * Material You style launcher. This Activity is a plain Android Activity: it
 * never loads native code, so a bad engine startup can never crash the launcher.
 */
public class RegsActivity extends Activity {
    public static final String EXTRA_GAME_PATH = "gamepath";
    public static final String EXTRA_STARTUP_COMMANDS = "startupcommands";

    private static final String TAG = "REGoldSrc";
    private static final String PREFS = "regoldsrc";
    private static final String PREF_PATH = "gamepath";
    private static final String PREF_TREE = "tree_uri";
    private static final String PREF_STARTUP_COMMANDS = "startup_commands";
    private static final String DEFAULT_STARTUP_COMMANDS = "map crossfire";
    private static final int REQ_TREE = 1001;
    private static final int REQ_LEGACY = 1002;
    private static final int REQ_MANAGE = 1003;
    private static final int REQ_SAVE_LOG = 1004;
    private static final String LOG_EXPORT_NAME = "regoldsrc_crash.log";

    private EditText pathEdit;
    private EditText commandsEdit;
    private TextView statusView;
    private String treeUri;

    private int primary;
    private int onPrimary;
    private int surface;
    private int surfaceContainer;
    private int onSurface;
    private int onSurfaceVariant;
    private int outline;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        resolveColors();
        buildUi();
        restoreSelection();
        updateStatus();
        requestStorageAccessIfNeeded();
        // The engine process dies on a native crash, so it cannot export the
        // file itself. Copy the previous session's log into Downloads now,
        // where the user can read it with any file manager (no adb needed).
        autoExportLastLog();
    }

    // ---------------------------------------------------------------------
    // Material You colors
    // ---------------------------------------------------------------------

    private void resolveColors() {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S) {
            primary = sysColor(android.R.color.system_accent1_200, R.color.md_primary);
            onPrimary = sysColor(android.R.color.system_accent1_800, R.color.md_on_primary);
            surface = sysColor(android.R.color.system_neutral1_900, R.color.md_surface);
            surfaceContainer = sysColor(android.R.color.system_neutral1_800, R.color.md_surface_container);
            onSurface = sysColor(android.R.color.system_neutral1_100, R.color.md_on_surface);
            onSurfaceVariant = sysColor(android.R.color.system_neutral2_400, R.color.md_on_surface_variant);
            outline = sysColor(android.R.color.system_neutral2_600, R.color.md_outline);
        } else {
            primary = fallback(R.color.md_primary);
            onPrimary = fallback(R.color.md_on_primary);
            surface = fallback(R.color.md_surface);
            surfaceContainer = fallback(R.color.md_surface_container);
            onSurface = fallback(R.color.md_on_surface);
            onSurfaceVariant = fallback(R.color.md_on_surface_variant);
            outline = fallback(R.color.md_outline);
        }
        getWindow().setStatusBarColor(surface);
        getWindow().setNavigationBarColor(surface);
        getWindow().setBackgroundDrawable(new GradientDrawable());
    }

    private int sysColor(int dynamic, int fallback) {
        try {
            return getResources().getColor(dynamic, getTheme());
        } catch (Exception e) {
            return fallback(fallback);
        }
    }

    private int fallback(int id) {
        return getResources().getColor(id);
    }

    private static GradientDrawable rounded(int fill, int strokeColor, float radiusDp, float strokeDp) {
        GradientDrawable d = new GradientDrawable();
        d.setShape(GradientDrawable.RECTANGLE);
        d.setCornerRadius(radiusDp);
        d.setColor(fill);
        if (strokeDp > 0) {
            d.setStroke((int) strokeDp, strokeColor);
        }
        return d;
    }

    private float dp(float value) {
        return value * getResources().getDisplayMetrics().density;
    }

    // ---------------------------------------------------------------------
    // UI
    // ---------------------------------------------------------------------

    private void buildUi() {
        ScrollView scroller = new ScrollView(this);
        scroller.setBackgroundColor(surface);
        scroller.setFillViewport(true);

        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        int pad = (int) dp(24);
        root.setPadding(pad, (int) dp(32), pad, (int) dp(32));
        scroller.addView(root, new ScrollView.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));

        TextView eyebrow = new TextView(this);
        eyebrow.setText("ANDROID NATIVE PORT");
        eyebrow.setTextColor(primary);
        eyebrow.setTextSize(11f);
        eyebrow.setTypeface(Typeface.DEFAULT_BOLD);
        eyebrow.setLetterSpacing(0.14f);
        root.addView(eyebrow);

        TextView title = new TextView(this);
        title.setText(R.string.launcher_title);
        title.setTextColor(onSurface);
        title.setTextSize(30f);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        title.setPadding(0, (int) dp(4), 0, (int) dp(4));
        root.addView(title);

        TextView subtitle = new TextView(this);
        subtitle.setText(R.string.launcher_subtitle);
        subtitle.setTextColor(onSurfaceVariant);
        subtitle.setTextSize(13f);
        subtitle.setPadding(0, 0, 0, (int) dp(20));
        root.addView(subtitle);

        LinearLayout card = card();
        root.addView(card, matchParent());
        ((LinearLayout.LayoutParams) card.getLayoutParams()).bottomMargin = (int) dp(12);

        TextView label = new TextView(this);
        label.setText(R.string.path_label);
        label.setTextColor(primary);
        label.setTextSize(11f);
        label.setTypeface(Typeface.DEFAULT_BOLD);
        label.setLetterSpacing(0.12f);
        card.addView(label);

        pathEdit = new EditText(this);
        pathEdit.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        pathEdit.setSingleLine(true);
        pathEdit.setHint(R.string.path_hint);
        pathEdit.setHintTextColor(onSurfaceVariant);
        pathEdit.setTextColor(onSurface);
        pathEdit.setTextSize(14f);
        pathEdit.setPadding((int) dp(14), (int) dp(12), (int) dp(14), (int) dp(12));
        pathEdit.setBackground(rounded(surface, outline, 16f, 1f));
        card.addView(pathEdit, matchParent());
        ((LinearLayout.LayoutParams) pathEdit.getLayoutParams()).topMargin = (int) dp(10);

        Button pick = tonalButton(getString(R.string.pick_folder), false);
        pick.setOnClickListener(v -> openTreePicker());
        card.addView(pick, matchParent());
        ((LinearLayout.LayoutParams) pick.getLayoutParams()).topMargin = (int) dp(12);

        LinearLayout commandsCard = card();
        root.addView(commandsCard, matchParent());
        ((LinearLayout.LayoutParams) commandsCard.getLayoutParams()).bottomMargin = (int) dp(12);

        TextView commandsLabel = new TextView(this);
        commandsLabel.setText("STARTUP COMMANDS");
        commandsLabel.setTextColor(primary);
        commandsLabel.setTextSize(11f);
        commandsLabel.setTypeface(Typeface.DEFAULT_BOLD);
        commandsLabel.setLetterSpacing(0.12f);
        commandsCard.addView(commandsLabel);

        commandsEdit = new EditText(this);
        commandsEdit.setInputType(InputType.TYPE_CLASS_TEXT
                | InputType.TYPE_TEXT_FLAG_MULTI_LINE
                | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        commandsEdit.setSingleLine(false);
        commandsEdit.setLines(4);
        commandsEdit.setGravity(Gravity.TOP | Gravity.START);
        commandsEdit.setHint("map crossfire\nsv_cheats 1");
        commandsEdit.setHintTextColor(onSurfaceVariant);
        commandsEdit.setTextColor(onSurface);
        commandsEdit.setTextSize(14f);
        commandsEdit.setPadding((int) dp(14), (int) dp(12), (int) dp(14), (int) dp(12));
        commandsEdit.setBackground(rounded(surface, outline, 16f, 1f));
        commandsCard.addView(commandsEdit, matchParent());
        ((LinearLayout.LayoutParams) commandsEdit.getLayoutParams()).topMargin = (int) dp(10);

        TextView commandsNote = new TextView(this);
        commandsNote.setText("One command per line. Executed after the engine loads.");
        commandsNote.setTextColor(onSurfaceVariant);
        commandsNote.setTextSize(11f);
        commandsCard.addView(commandsNote);
        ((LinearLayout.LayoutParams) commandsNote.getLayoutParams()).topMargin = (int) dp(8);

        Button launch = tonalButton(getString(R.string.launch_engine), true);
        launch.setOnClickListener(v -> launchEngine());
        root.addView(launch, matchParent());
        ((LinearLayout.LayoutParams) launch.getLayoutParams()).topMargin = (int) dp(4);

        Button allFiles = tonalButton(getString(R.string.grant_all_files), false);
        allFiles.setOnClickListener(v -> openAllFilesSettings());
        root.addView(allFiles, matchParent());
        ((LinearLayout.LayoutParams) allFiles.getLayoutParams()).topMargin = (int) dp(10);

        Button legacy = tonalButton(getString(R.string.grant_legacy), false);
        legacy.setOnClickListener(v -> requestStorageAccessIfNeeded());
        root.addView(legacy, matchParent());
        ((LinearLayout.LayoutParams) legacy.getLayoutParams()).topMargin = (int) dp(8);

        Button debugLog = tonalButton("VIEW DEBUG LOG", false);
        debugLog.setOnClickListener(v -> showDebugLog());
        root.addView(debugLog, matchParent());
        ((LinearLayout.LayoutParams) debugLog.getLayoutParams()).topMargin = (int) dp(8);

        Button exportLog = tonalButton("EXPORT DEBUG LOG TO FILE", false);
        exportLog.setOnClickListener(v -> exportDebugLog());
        root.addView(exportLog, matchParent());
        ((LinearLayout.LayoutParams) exportLog.getLayoutParams()).topMargin = (int) dp(8);

        statusView = new TextView(this);
        statusView.setTextColor(onSurfaceVariant);
        statusView.setTextSize(12f);
        statusView.setPadding((int) dp(4), (int) dp(12), (int) dp(4), 0);
        root.addView(statusView, matchParent());
        ((LinearLayout.LayoutParams) statusView.getLayoutParams()).topMargin = (int) dp(8);

        TextView note = new TextView(this);
        note.setText(R.string.launcher_note);
        note.setTextColor(onSurfaceVariant);
        note.setTextSize(11f);
        note.setPadding(0, (int) dp(16), 0, 0);
        root.addView(note);

        setContentView(scroller);
    }

    private LinearLayout card() {
        LinearLayout card = new LinearLayout(this);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setBackground(rounded(surfaceContainer, outline, 28f, 1f));
        card.setPadding((int) dp(18), (int) dp(18), (int) dp(18), (int) dp(18));
        return card;
    }

    private Button tonalButton(String text, boolean filled) {
        Button b = new Button(this);
        b.setText(text);
        b.setAllCaps(false);
        b.setTextSize(14f);
        b.setTypeface(Typeface.DEFAULT_BOLD);
        b.setMinHeight((int) dp(50));
        b.setGravity(Gravity.CENTER);
        b.setTextColor(filled ? onPrimary : primary);
        b.setBackground(rounded(filled ? primary : surfaceContainer,
                filled ? primary : outline, 24f, filled ? 0f : 1f));
        b.setPadding((int) dp(16), 0, (int) dp(16), 0);
        return b;
    }

    private LinearLayout.LayoutParams matchParent() {
        return new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
    }

    // ---------------------------------------------------------------------
    // Launch
    // ---------------------------------------------------------------------

    private void launchEngine() {
        String path = normalizeBasePath(pathEdit.getText().toString().trim());
        pathEdit.setText(path);
        if (path.isEmpty()) {
            Toast.makeText(this, R.string.choose_folder_first, Toast.LENGTH_SHORT).show();
            return;
        }

        String problem = gameAssetsProblem(path);
        if (problem != null) {
            statusView.setText(problem);
            Toast.makeText(this, problem, Toast.LENGTH_LONG).show();
            return;
        }

        warnIfGfxMissing(path);

        saveSelection(path, treeUri);
        Intent intent = new Intent(this, EngineActivity.class);
        intent.putExtra(EXTRA_GAME_PATH, path);
        intent.putExtra(EXTRA_STARTUP_COMMANDS,
                commandsEdit == null ? "" : commandsEdit.getText().toString());
        startActivity(intent);
    }

    private static String normalizeBasePath(String raw) {
        File f = new File(raw);
        while (f != null) {
            String name = f.getName().toLowerCase();
            if (name.equals("valve") || name.equals("cstrike")) {
                f = f.getParentFile();
            } else {
                break;
            }
        }
        return f == null ? raw : f.getAbsolutePath();
    }

    private static String gameAssetsProblem(String basePath) {
        File root = new File(basePath);
        if (!root.isDirectory()) {
            return "Selected folder does not exist: " + basePath;
        }

        File valve = new File(root, "valve/liblist.gam");
        if (valve.isFile()) {
            return null;
        }
        File cstrike = new File(root, "cstrike/liblist.gam");
        if (cstrike.isFile()) {
            return null;
        }
        return "Choose the parent folder that contains valve/ (for example .../GoldSource), not valve/ itself. client and game modules are bundled in the APK.";
    }

    private String gameAssetsWarning(String basePath) {
        File root = new File(basePath);
        if (!root.isDirectory()) {
            return null;
        }

        String gameDir = null;
        if (new File(root, "valve/liblist.gam").isFile()) {
            gameDir = "valve";
        } else if (new File(root, "cstrike/liblist.gam").isFile()) {
            gameDir = "cstrike";
        }
        if (gameDir == null) {
            return null;
        }

        if (new File(root, gameDir + "/gfx.wad").isFile() || new File(root, "gfx.wad").isFile()) {
            return null;
        }
        return getString(R.string.warning_missing_gfx,
                new File(root, gameDir + "/gfx.wad").getAbsolutePath());
    }

    private void warnIfGfxMissing(String basePath) {
        String warning = gameAssetsWarning(basePath);
        if (warning == null) {
            return;
        }
        Log.w(TAG, warning);
        statusView.setText(warning);
        Toast.makeText(this, warning, Toast.LENGTH_LONG).show();
    }

    private void showDebugLog() {
        File log = new File(getFilesDir(), "regoldsrc.log");
        String text;
        try {
            if (!log.isFile() || log.length() == 0) {
                text = "No engine log yet. Launch the engine first.";
            } else {
                long length = log.length();
                long start = Math.max(0, length - 16000);
                byte[] bytes = new byte[(int) (length - start)];
                RandomAccessFile reader = new RandomAccessFile(log, "r");
                try {
                    reader.seek(start);
                    reader.readFully(bytes);
                } finally {
                    reader.close();
                }
                text = new String(bytes, "UTF-8");
            }
        } catch (Exception e) {
            text = "Could not read log: " + e;
        }

        TextView view = new TextView(this);
        view.setText(text);
        view.setTextSize(11f);
        view.setTextColor(onSurface);
        view.setPadding((int) dp(16), (int) dp(12), (int) dp(16), (int) dp(12));

        ScrollView scroll = new ScrollView(this);
        scroll.addView(view);

        new AlertDialog.Builder(this)
                .setTitle("DEBUG LOG")
                .setView(scroll)
                .setPositiveButton("OK", null)
                .show();
    }

    // ---------------------------------------------------------------------
    // Crash/debug log export (works without adb)
    // ---------------------------------------------------------------------

    private File engineLogFile() {
        return new File(getFilesDir(), "regoldsrc.log");
    }

    /** Best-effort copy into public Downloads. Returns false when scoped
     * storage blocks direct writes; the caller then falls back to SAF. */
    private boolean exportLogDirectly() {
        File src = engineLogFile();
        if (!src.isFile() || src.length() == 0) {
            return false;
        }
        try {
            File downloads = Environment.getExternalStoragePublicDirectory(
                    Environment.DIRECTORY_DOWNLOADS);
            if (downloads == null) {
                return false;
            }
            if (!downloads.isDirectory() && !downloads.mkdirs()) {
                return false;
            }
            File dst = new File(downloads, LOG_EXPORT_NAME);
            copyStream(new FileInputStream(src), new FileOutputStream(dst));
            Log.i(TAG, "exported debug log to " + dst.getAbsolutePath());
            return true;
        } catch (Exception e) {
            Log.w(TAG, "direct log export failed", e);
            return false;
        }
    }

    private static void copyStream(InputStream in, OutputStream out) throws IOException {
        try {
            byte[] buffer = new byte[16384];
            int count;
            while ((count = in.read(buffer)) > 0) {
                out.write(buffer, 0, count);
            }
            out.flush();
        } finally {
            try {
                in.close();
            } catch (IOException ignored) {
            }
            try {
                out.close();
            } catch (IOException ignored) {
            }
        }
    }

    private void autoExportLastLog() {
        if (exportLogDirectly()) {
            Toast.makeText(this, "Debug log saved to Downloads/" + LOG_EXPORT_NAME,
                    Toast.LENGTH_SHORT).show();
        }
    }

    private void exportDebugLog() {
        File src = engineLogFile();
        if (!src.isFile() || src.length() == 0) {
            Toast.makeText(this, "No engine log yet. Launch the engine first.",
                    Toast.LENGTH_SHORT).show();
            return;
        }
        if (exportLogDirectly()) {
            Toast.makeText(this, "Debug log saved to Downloads/" + LOG_EXPORT_NAME,
                    Toast.LENGTH_LONG).show();
            return;
        }

        // Android 11+ without "All files access": let the user pick a place.
        Intent intent = new Intent(Intent.ACTION_CREATE_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("text/plain");
        intent.putExtra(Intent.EXTRA_TITLE, LOG_EXPORT_NAME);
        try {
            startActivityForResult(intent, REQ_SAVE_LOG);
        } catch (ActivityNotFoundException e) {
            Toast.makeText(this, "No file picker available; use VIEW DEBUG LOG instead.",
                    Toast.LENGTH_LONG).show();
        }
    }

    // ---------------------------------------------------------------------
    // Folder picker / paths
    // ---------------------------------------------------------------------

    private void openTreePicker() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION
                | Intent.FLAG_GRANT_WRITE_URI_PERMISSION
                | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.O && treeUri != null) {
            try {
                intent.putExtra(DocumentsContract.EXTRA_INITIAL_URI, Uri.parse(treeUri));
            } catch (Exception ignored) {
            }
        }
        startActivityForResult(intent, REQ_TREE);
    }

    @Override
    protected void onActivityResult(int request, int result, Intent data) {
        if (request == REQ_SAVE_LOG) {
            if (result == Activity.RESULT_OK && data != null && data.getData() != null) {
                try {
                    File src = engineLogFile();
                    OutputStream out = getContentResolver().openOutputStream(data.getData());
                    if (out != null) {
                        copyStream(new FileInputStream(src), out);
                        Toast.makeText(this, "Debug log exported.", Toast.LENGTH_SHORT).show();
                    } else {
                        Toast.makeText(this, "Could not open the selected file.",
                                Toast.LENGTH_SHORT).show();
                    }
                } catch (Exception e) {
                    Toast.makeText(this, "Export failed: " + e, Toast.LENGTH_LONG).show();
                }
            }
            return;
        }
        if (request == REQ_TREE) {
            if (result == Activity.RESULT_OK && data != null && data.getData() != null) {
                Uri tree = data.getData();
                int flags = Intent.FLAG_GRANT_READ_URI_PERMISSION
                        | Intent.FLAG_GRANT_WRITE_URI_PERMISSION;
                try {
                    getContentResolver().takePersistableUriPermission(tree, flags);
                } catch (SecurityException e) {
                    Log.w(TAG, "Could not persist tree permission: " + tree, e);
                }
                treeUri = tree.toString();
                String path = treeUriToPath(this, tree);
                pathEdit.setText(path);
                saveSelection(path, treeUri);
                updateStatus();
                Toast.makeText(this, R.string.folder_selected, Toast.LENGTH_SHORT).show();
            }
            return;
        }
        if (request == REQ_MANAGE || request == REQ_LEGACY) {
            updateStatus();
            return;
        }
        super.onActivityResult(request, result, data);
    }

    static String treeUriToPath(Context context, Uri uri) {
        if (uri == null) {
            return "";
        }
        if ("file".equalsIgnoreCase(uri.getScheme())) {
            return uri.getPath() == null ? uri.toString() : uri.getPath();
        }
        if (!"content".equalsIgnoreCase(uri.getScheme())) {
            String raw = uri.toString();
            return raw.startsWith("/") ? raw : treeUriToPath(null, Uri.fromFile(new File(raw)));
        }

        String docId = null;
        try {
            docId = DocumentsContract.getTreeDocumentId(uri);
        } catch (Exception ignored) {
            try {
                docId = DocumentsContract.getDocumentId(uri);
            } catch (Exception ignored2) {
            }
        }

        if ("com.android.externalstorage.documents".equals(uri.getAuthority()) && docId != null) {
            String path = docIdToPath(docId);
            if (path != null) {
                return path;
            }
        }

        String data = queryData(context, uri, docId);
        if (data != null && !data.isEmpty()) {
            return data;
        }

        String decoded = Uri.decode(uri.toString());
        String[] markers = { "/tree/", "/document/", "tree/", "document/" };
        for (String marker : markers) {
            int start = decoded.indexOf(marker);
            if (start < 0) {
                continue;
            }
            String tail = decoded.substring(start + marker.length());
            int q = tail.indexOf('?');
            if (q >= 0) {
                tail = tail.substring(0, q);
            }
            String path = docIdToPath(tail);
            if (path != null) {
                return path;
            }
        }
        return uri.toString();
    }

    private static String docIdToPath(String docId) {
        if (docId == null || docId.isEmpty()) {
            return null;
        }
        if (docId.startsWith("raw:")) {
            return docId.substring(4);
        }
        int colon = docId.indexOf(':');
        String root = colon >= 0 ? docId.substring(0, colon) : docId;
        String tail = colon >= 0 ? docId.substring(colon + 1) : "";
        String base;
        if (root.equals("primary") || root.equals("home") || root.isEmpty()) {
            base = EnvironmentCompat.externalStorage();
        } else if (root.startsWith("root_")) {
            base = "/storage/" + root.substring(5);
        } else {
            base = "/storage/" + root;
        }
        if (tail.isEmpty()) {
            return base;
        }
        while (tail.startsWith("/")) {
            tail = tail.substring(1);
        }
        return base + "/" + tail.replace('\\', '/');
    }

    private static String queryData(Context context, Uri treeUri, String docId) {
        if (context == null) {
            return null;
        }
        Uri query = treeUri;
        if (docId != null) {
            try {
                query = DocumentsContract.buildDocumentUriUsingTree(treeUri, docId);
            } catch (Exception ignored) {
            }
        }
        Cursor cursor = null;
        try {
            cursor = context.getContentResolver().query(
                    query, new String[] { "_data" }, null, null, null);
            if (cursor != null && cursor.moveToFirst()) {
                int col = cursor.getColumnIndex("_data");
                if (col >= 0) {
                    return cursor.getString(col);
                }
            }
        } catch (Exception ignored) {
        } finally {
            if (cursor != null) {
                cursor.close();
            }
        }
        return null;
    }

    /** Tiny indirection so Environment.getExternalStorageDirectory stays in one place. */
    private static final class EnvironmentCompat {
        static String externalStorage() {
            return android.os.Environment.getExternalStorageDirectory().getAbsolutePath();
        }
    }

    // ---------------------------------------------------------------------
    // Preferences / permissions
    // ---------------------------------------------------------------------

    private void restoreSelection() {
        SharedPreferences prefs = getSharedPreferences(PREFS, MODE_PRIVATE);
        String path = prefs.getString(PREF_PATH, "");
        treeUri = prefs.getString(PREF_TREE, null);
        if (!path.isEmpty()) {
            pathEdit.setText(path);
        }
        if (commandsEdit != null) {
            commandsEdit.setText(prefs.getString(PREF_STARTUP_COMMANDS, DEFAULT_STARTUP_COMMANDS));
        }
    }

    private void saveSelection(String path, String uri) {
        SharedPreferences.Editor e = getSharedPreferences(PREFS, MODE_PRIVATE).edit();
        e.putString(PREF_PATH, path);
        if (uri != null) {
            e.putString(PREF_TREE, uri);
        }
        if (commandsEdit != null) {
            e.putString(PREF_STARTUP_COMMANDS, commandsEdit.getText().toString());
        }
        e.apply();
    }

    private void updateStatus() {
        if (statusView == null) {
            return;
        }
        String path = pathEdit == null ? "" : pathEdit.getText().toString().trim();
        StringBuilder b = new StringBuilder();
        b.append(getString(R.string.status_path)).append(' ')
                .append(path.isEmpty() ? getString(R.string.status_none) : path);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            b.append('\n').append(getString(R.string.status_all_files)).append(' ')
                    .append(android.os.Environment.isExternalStorageManager()
                            ? getString(R.string.status_granted) : getString(R.string.status_missing));
        } else {
            boolean read = checkSelfPermission(Manifest.permission.READ_EXTERNAL_STORAGE)
                    == PackageManager.PERMISSION_GRANTED;
            boolean write = checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE)
                    == PackageManager.PERMISSION_GRANTED;
            b.append('\n').append(getString(R.string.status_legacy)).append(' ')
                    .append((read && write) ? getString(R.string.status_granted)
                            : getString(R.string.status_missing));
        }
        b.append('\n').append(getString(R.string.status_tree)).append(' ')
                .append(hasTreePermission() ? getString(R.string.status_granted)
                        : getString(R.string.status_none));
        String warning = gameAssetsWarning(path);
        if (warning != null) {
            b.append('\n').append(warning);
        }
        statusView.setText(b.toString());
    }

    private boolean hasTreePermission() {
        if (treeUri == null) {
            return false;
        }
        Uri target = Uri.parse(treeUri);
        for (android.content.UriPermission p : getContentResolver().getPersistedUriPermissions()) {
            if (p.getUri().equals(target) && p.isReadPermission()) {
                return true;
            }
        }
        return false;
    }

    private void requestStorageAccessIfNeeded() {
        if (Build.VERSION.SDK_INT >= 33) {
            updateStatus();
            return;
        }
        List<String> needed = new ArrayList<>();
        if (checkSelfPermission(Manifest.permission.READ_EXTERNAL_STORAGE)
                != PackageManager.PERMISSION_GRANTED) {
            needed.add(Manifest.permission.READ_EXTERNAL_STORAGE);
        }
        if (Build.VERSION.SDK_INT <= Build.VERSION_CODES.Q &&
                checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE)
                        != PackageManager.PERMISSION_GRANTED) {
            needed.add(Manifest.permission.WRITE_EXTERNAL_STORAGE);
        }
        if (!needed.isEmpty()) {
            requestPermissions(needed.toArray(new String[0]), REQ_LEGACY);
        } else {
            updateStatus();
        }
    }

    @Override
    public void onRequestPermissionsResult(int code, String[] permissions, int[] grants) {
        if (code == REQ_LEGACY) {
            updateStatus();
            return;
        }
        super.onRequestPermissionsResult(code, permissions, grants);
    }

    private void openAllFilesSettings() {
        if (Build.VERSION.SDK_INT < Build.VERSION_CODES.R) {
            Toast.makeText(this, R.string.all_files_not_needed, Toast.LENGTH_SHORT).show();
            requestStorageAccessIfNeeded();
            return;
        }
        try {
            Intent i = new Intent(Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION,
                    Uri.parse("package:" + getPackageName()));
            startActivityForResult(i, REQ_MANAGE);
        } catch (ActivityNotFoundException e) {
            try {
                startActivityForResult(new Intent(Settings.ACTION_MANAGE_ALL_FILES_ACCESS_PERMISSION),
                        REQ_MANAGE);
            } catch (ActivityNotFoundException e2) {
                Toast.makeText(this, R.string.all_files_unavailable, Toast.LENGTH_LONG).show();
            }
        }
    }

    @Override
    protected void onResume() {
        super.onResume();
        updateStatus();
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_DRAWS_SYSTEM_BAR_BACKGROUNDS);
    }
}
