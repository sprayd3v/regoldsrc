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
import android.text.Editable;
import android.text.InputType;
import android.text.TextWatcher;
import android.util.Log;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
import android.view.WindowManager;
import android.widget.Button;
import android.widget.EditText;
import android.widget.HorizontalScrollView;
import android.widget.ImageView;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.Switch;
import android.widget.TextView;
import android.widget.Toast;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileInputStream;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.io.RandomAccessFile;
import java.util.ArrayList;
import java.util.List;

/**
 * REGoldSrc launcher.
 *
 * Home shows Half-Life and Counter-Strike banners that launch the selected
 * game directly. Settings contains game folder, internal render resolution,
 * stretched resolution, experimental engine options and custom touch buttons.
 */
public class RegsActivity extends Activity {
    public static final String EXTRA_GAME_PATH = "gamepath";
    public static final String EXTRA_GAME_DIR = "gamedir";
    public static final String EXTRA_STARTUP_COMMANDS = "startupcommands";
    public static final String EXTRA_RENDER_WIDTH = "render_width";
    public static final String EXTRA_RENDER_HEIGHT = "render_height";
    public static final String EXTRA_STRETCH_MODE = "stretch_mode";

    private static final String TAG = "REGoldSrc";
    private static final String PREFS = "regoldsrc";
    private static final String PREF_PATH = "gamepath";
    private static final String PREF_TREE = "tree_uri";
    private static final String PREF_STARTUP_COMMANDS = "startup_commands";
    private static final String DEFAULT_STARTUP_COMMANDS = "map crossfire";
    private static final String PREF_GAME_DIR = "selected_game";
    private static final String PREF_RENDER_MODE = "render_mode";
    private static final String PREF_RENDER_CUSTOM_HEIGHT = "render_custom_height";
    private static final String PREF_STRETCH_ENABLED = "stretch_enabled";
    private static final String PREF_STRETCH_PRESET = "stretch_preset";
    private static final String PREF_STRETCH_CUSTOM_WIDTH = "stretch_custom_width";
    private static final String PREF_STRETCH_CUSTOM_HEIGHT = "stretch_custom_height";
    private static final String PREF_GYRO = "exp_gyro";
    private static final String PREF_GYRO_SENS = "exp_gyro_sens";
    private static final String PREF_UNCAPPED_FPS = "exp_uncapped_fps";
    private static final String PREF_SHOW_FPS = "exp_show_fps";
    private static final String PREF_R_NOVIS = "exp_r_novis";
    private static final String PREF_RAW_INPUT = "exp_raw_input";
    private static final String PREF_TOUCH_SENS = "exp_touch_sens";
    private static final String PREF_TOUCH_INVERT = "exp_touch_invert";
    private static final int REQ_TREE = 1001;
    private static final int REQ_LEGACY = 1002;
    private static final int REQ_MANAGE = 1003;
    private static final int REQ_SAVE_LOG = 1004;
    private static final String LOG_EXPORT_NAME = "regoldsrc_crash.log";
    private static final String[] RES_LABELS = { "Native", "480p", "540p", "720p", "1080p", "Custom" };
    private static final int[] RES_HEIGHTS = { 0, 480, 540, 720, 1080 };
    private static final String[] STRETCH_LABELS = { "800x600", "1024x768", "1280x960", "1440x1080", "Custom" };
    private static final int[] STRETCH_W = { 800, 1024, 1280, 1440 };
    private static final int[] STRETCH_H = { 600, 768, 960, 1080 };
    private static final int TAB_HOME = 0;
    private static final int TAB_SETTINGS = 1;

    private EditText pathEdit;
    private EditText commandsEdit;
    private EditText customHeightEdit;
    private EditText stretchWidthEdit;
    private EditText stretchHeightEdit;
    private EditText gyroSensEdit;
    private EditText touchSensEdit;
    private TextView statusView;
    private TextView homeSummary;
    private LinearLayout contentRoot;
    private LinearLayout navHome;
    private LinearLayout navSettings;
    private LinearLayout customListContainer;
    private EditText customLabelEdit;
    private EditText customCommandEdit;
    private Switch customToggleSwitch;
    private String treeUri;
    private int currentTab = TAB_HOME;
    private int renderMode = 1;
    private int stretchPreset = 1;
    private boolean stretchEnabled = false;

    private static class CustomButton {
        String label;
        String command;
        boolean toggle;
    }

    private final List<CustomButton> customButtons = new ArrayList<>();

    private int primary;
    private int onPrimary;
    private int surface;
    private int surfaceContainer;
    private int onSurface;
    private int onSurfaceVariant;
    private int outline;

    private interface IntCallback {
        void run(int value);
    }

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        resolveColors();
        loadCustomButtons();
        loadSettings();
        buildUi();
        restoreSelection();
        showTab(TAB_HOME);
        updateStatus();
        requestStorageAccessIfNeeded();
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
    // Root UI + bottom navigation
    // ---------------------------------------------------------------------

    private void buildUi() {
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        root.setBackgroundColor(surface);

        ScrollView scroller = new ScrollView(this);
        scroller.setBackgroundColor(surface);
        scroller.setFillViewport(true);
        contentRoot = new LinearLayout(this);
        contentRoot.setOrientation(LinearLayout.VERTICAL);
        int pad = (int) dp(20);
        contentRoot.setPadding(pad, (int) dp(24), pad, (int) dp(28));
        scroller.addView(contentRoot, new ScrollView.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        root.addView(scroller, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, 0, 1f));

        LinearLayout nav = new LinearLayout(this);
        nav.setOrientation(LinearLayout.HORIZONTAL);
        nav.setBackgroundColor(surfaceContainer);
        nav.setPadding((int) dp(12), (int) dp(8), (int) dp(12), (int) dp(10));

        navHome = navTab("⌂  HOME");
        navHome.setOnClickListener(v -> showTab(TAB_HOME));
        nav.addView(navHome, new LinearLayout.LayoutParams(0, (int) dp(48), 1f));

        navSettings = navTab("⚙  SETTINGS");
        navSettings.setOnClickListener(v -> showTab(TAB_SETTINGS));
        LinearLayout.LayoutParams settingsLp = new LinearLayout.LayoutParams(0, (int) dp(48), 1f);
        settingsLp.leftMargin = (int) dp(8);
        nav.addView(navSettings, settingsLp);

        root.addView(nav, new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT));
        setContentView(root);
    }

    private LinearLayout navTab(String text) {
        LinearLayout tab = new LinearLayout(this);
        tab.setOrientation(LinearLayout.HORIZONTAL);
        tab.setGravity(Gravity.CENTER);
        tab.setClickable(true);
        tab.setFocusable(true);
        TextView label = new TextView(this);
        label.setText(text);
        label.setTextSize(13f);
        label.setTypeface(Typeface.DEFAULT_BOLD);
        label.setLetterSpacing(0.08f);
        tab.addView(label);
        return tab;
    }

    private void styleNav() {
        for (int i = 0; i < 2; i++) {
            LinearLayout tab = i == 0 ? navHome : navSettings;
            TextView label = (TextView) tab.getChildAt(0);
            boolean selected = (i == currentTab);
            tab.setBackground(selected
                    ? rounded(primary, primary, 24f, 0f)
                    : rounded(surfaceContainer, 0, 24f, 0f));
            label.setTextColor(selected ? onPrimary : onSurfaceVariant);
        }
    }

    private void showTab(int tab) {
        if (currentTab == TAB_SETTINGS && tab != TAB_SETTINGS) {
            saveSettings();
        }
        currentTab = tab;
        styleNav();
        contentRoot.removeAllViews();
        pathEdit = null;
        commandsEdit = null;
        customHeightEdit = null;
        stretchWidthEdit = null;
        stretchHeightEdit = null;
        gyroSensEdit = null;
        touchSensEdit = null;
        statusView = null;
        homeSummary = null;
        customListContainer = null;
        customLabelEdit = null;
        customCommandEdit = null;
        customToggleSwitch = null;
        if (tab == TAB_HOME) {
            buildHome();
        } else {
            buildSettings();
            updateStatus();
        }
    }

    // ---------------------------------------------------------------------
    // Home page
    // ---------------------------------------------------------------------

    private void buildHome() {
        addHeader("REGoldSrc", "Choose a game and jump straight in.");

        homeSummary = new TextView(this);
        homeSummary.setTextColor(onSurfaceVariant);
        homeSummary.setTextSize(12f);
        homeSummary.setPadding((int) dp(2), 0, (int) dp(2), (int) dp(14));
        contentRoot.addView(homeSummary, matchParent());

        addGameCard("HALF-LIFE", "valve", R.drawable.banner_halflife,
                "GoldSrc · single-player & LAN", "Half-Life");
        addGameCard("COUNTER-STRIKE 1.6", "cstrike", R.drawable.banner_cstrike,
                "GoldSrc · online / LAN / bots", "Counter-Strike 1.6");

        TextView note = new TextView(this);
        note.setText("Tap a banner to launch that game. Configure resolution, stretched mode, gyroscope and custom touch keys from Settings.");
        note.setTextColor(onSurfaceVariant);
        note.setTextSize(11f);
        note.setPadding((int) dp(2), (int) dp(6), (int) dp(2), 0);
        contentRoot.addView(note, matchParent());
        refreshHomeSummary();
    }

    private void addHeader(String titleText, String subtitleText) {
        TextView eyebrow = new TextView(this);
        eyebrow.setText("ANDROID NATIVE PORT");
        eyebrow.setTextColor(primary);
        eyebrow.setTextSize(11f);
        eyebrow.setTypeface(Typeface.DEFAULT_BOLD);
        eyebrow.setLetterSpacing(0.14f);
        contentRoot.addView(eyebrow);

        TextView title = new TextView(this);
        title.setText(titleText);
        title.setTextColor(onSurface);
        title.setTextSize(28f);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        title.setPadding(0, (int) dp(4), 0, (int) dp(2));
        contentRoot.addView(title);

        TextView subtitle = new TextView(this);
        subtitle.setText(subtitleText);
        subtitle.setTextColor(onSurfaceVariant);
        subtitle.setTextSize(13f);
        subtitle.setPadding(0, 0, 0, (int) dp(16));
        contentRoot.addView(subtitle);
    }

    private void addGameCard(String heading, String gameDir, int bannerRes, String subtitle, String displayName) {
        String path = getCurrentPath();
        boolean installed = isGameInstalled(path, gameDir);

        LinearLayout card = new LinearLayout(this);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setBackground(rounded(surfaceContainer, outline, 24f, 1f));
        card.setClickable(true);
        card.setFocusable(true);
        card.setAlpha(installed ? 1.0f : 0.62f);
        card.setOnClickListener(v -> launchEngine(gameDir));

        ImageView banner = new ImageView(this);
        banner.setImageResource(bannerRes);
        banner.setScaleType(ImageView.ScaleType.CENTER_CROP);
        banner.setContentDescription(displayName + " banner");
        LinearLayout.LayoutParams bannerLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, (int) dp(150));
        card.addView(banner, bannerLp);

        LinearLayout body = new LinearLayout(this);
        body.setOrientation(LinearLayout.VERTICAL);
        body.setPadding((int) dp(16), (int) dp(12), (int) dp(16), (int) dp(14));
        card.addView(body, matchParent());

        LinearLayout titleRow = new LinearLayout(this);
        titleRow.setOrientation(LinearLayout.HORIZONTAL);
        titleRow.setGravity(Gravity.CENTER_VERTICAL);
        TextView title = new TextView(this);
        title.setText(heading);
        title.setTextColor(onSurface);
        title.setTextSize(18f);
        title.setTypeface(Typeface.DEFAULT_BOLD);
        titleRow.addView(title, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        TextView play = new TextView(this);
        play.setText(installed ? "TAP TO PLAY  ▶" : "NOT INSTALLED");
        play.setTextColor(installed ? onPrimary : onSurfaceVariant);
        play.setTextSize(11f);
        play.setTypeface(Typeface.DEFAULT_BOLD);
        play.setPadding((int) dp(10), (int) dp(5), (int) dp(10), (int) dp(5));
        play.setBackground(rounded(installed ? primary : surface,
                installed ? primary : outline, 16f, 1f));
        titleRow.addView(play);
        body.addView(titleRow, matchParent());

        TextView sub = new TextView(this);
        sub.setText(subtitle);
        sub.setTextColor(onSurfaceVariant);
        sub.setTextSize(12f);
        sub.setPadding(0, (int) dp(6), 0, 0);
        body.addView(sub, matchParent());

        TextView state = new TextView(this);
        if (installed) {
            state.setText("Installed  •  " + gameDir + "/liblist.gam");
            state.setTextColor(primary);
        } else {
            state.setText("Missing " + gameDir + "/liblist.gam under: " + (path.isEmpty() ? "(no folder selected)" : path));
            state.setTextColor(onSurfaceVariant);
        }
        state.setTextSize(11f);
        state.setPadding(0, (int) dp(4), 0, 0);
        body.addView(state, matchParent());

        LinearLayout.LayoutParams cardLp = matchParent();
        cardLp.bottomMargin = (int) dp(14);
        contentRoot.addView(card, cardLp);
    }

    private void refreshHomeSummary() {
        if (homeSummary == null) {
            return;
        }
        String path = getCurrentPath();
        StringBuilder sb = new StringBuilder();
        sb.append("Game folder: ").append(path.isEmpty() ? "not selected (open Settings)" : path);
        if (stretchEnabled) {
            int w = getStretchWidth();
            int h = getStretchHeight();
            sb.append("\nDisplay: stretched ").append(w).append("x").append(h)
                    .append("  •  Gyro ").append(getPrefs().getBoolean(PREF_GYRO, true) ? "ON" : "OFF");
        } else {
            int h = getRenderHeight();
            sb.append("\nDisplay: ").append(h <= 0 ? "native resolution" : h + "p (aspect matched)")
                    .append("  •  Gyro ").append(getPrefs().getBoolean(PREF_GYRO, true) ? "ON" : "OFF");
        }
        homeSummary.setText(sb.toString());
    }

    private String getCurrentPath() {
        if (pathEdit != null) {
            return pathEdit.getText().toString().trim();
        }
        return getPrefs().getString(PREF_PATH, "");
    }

    private boolean isGameInstalled(String basePath, String gameDir) {
        if (basePath == null || basePath.isEmpty()) {
            return false;
        }
        return new File(new File(basePath, gameDir), "liblist.gam").isFile();
    }

    // ---------------------------------------------------------------------
    // Settings page
    // ---------------------------------------------------------------------

    private void buildSettings() {
        addHeader("Settings", "Launch options, resolution and experimental tweaks.");

        // ---- Game folder -------------------------------------------------
        LinearLayout folderCard = card();
        contentRoot.addView(folderCard, matchParent());
        ((LinearLayout.LayoutParams) folderCard.getLayoutParams()).bottomMargin = (int) dp(12);
        folderCard.addView(sectionLabel("GAME FOLDER"));

        pathEdit = styledEdit(getPrefs().getString(PREF_PATH, ""), getString(R.string.path_hint), true);
        folderCard.addView(pathEdit, matchParent());
        ((LinearLayout.LayoutParams) pathEdit.getLayoutParams()).topMargin = (int) dp(10);

        Button pick = tonalButton(getString(R.string.pick_folder), false);
        pick.setOnClickListener(v -> openTreePicker());
        folderCard.addView(pick, matchParent());
        ((LinearLayout.LayoutParams) pick.getLayoutParams()).topMargin = (int) dp(10);

        statusView = new TextView(this);
        statusView.setTextColor(onSurfaceVariant);
        statusView.setTextSize(12f);
        statusView.setPadding((int) dp(2), (int) dp(10), (int) dp(2), 0);
        folderCard.addView(statusView, matchParent());

        // ---- Resolution --------------------------------------------------
        LinearLayout resCard = card();
        contentRoot.addView(resCard, matchParent());
        ((LinearLayout.LayoutParams) resCard.getLayoutParams()).bottomMargin = (int) dp(12);
        resCard.addView(sectionLabel("RENDER RESOLUTION"));
        TextView resNote = new TextView(this);
        resNote.setText("Internal render height. Native = full display resolution (slower). Lower values boost FPS.");
        resNote.setTextColor(onSurfaceVariant);
        resNote.setTextSize(11f);
        resNote.setPadding(0, (int) dp(4), 0, (int) dp(10));
        resCard.addView(resNote, matchParent());

        ChipRow resChips = addChipRow(resCard, RES_LABELS, renderMode, index -> {
            renderMode = index;
            if (customHeightEdit != null) {
                customHeightEdit.setVisibility(index == 5 ? View.VISIBLE : View.GONE);
            }
        });
        customHeightEdit = styledEdit(getPrefs().getString(PREF_RENDER_CUSTOM_HEIGHT, "600"), "Custom height (px)", true);
        customHeightEdit.setInputType(InputType.TYPE_CLASS_NUMBER);
        resCard.addView(customHeightEdit, matchParent());
        LinearLayout.LayoutParams customLp = (LinearLayout.LayoutParams) customHeightEdit.getLayoutParams();
        customLp.topMargin = (int) dp(10);
        customHeightEdit.setVisibility(renderMode == 5 ? View.VISIBLE : View.GONE);
        resChips.setSelected(renderMode);

        View divider = new View(this);
        divider.setBackgroundColor(outline);
        LinearLayout.LayoutParams divLp = new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, (int) dp(1));
        divLp.topMargin = (int) dp(16);
        divLp.bottomMargin = (int) dp(12);
        resCard.addView(divider, divLp);

        Switch stretchSwitch = new Switch(this);
        stretchSwitch.setText("Stretched resolution");
        stretchSwitch.setTextColor(onSurface);
        stretchSwitch.setTextSize(14f);
        stretchSwitch.setTypeface(Typeface.DEFAULT_BOLD);
        stretchSwitch.setChecked(stretchEnabled);
        resCard.addView(stretchSwitch, matchParent());

        TextView stretchNote = new TextView(this);
        stretchNote.setText("Off: keeps the display aspect ratio, nothing looks squashed.\nOn: renders a fixed resolution (e.g. 1024x768) and stretches it to fill the whole screen — classic CS stretched look.");
        stretchNote.setTextColor(onSurfaceVariant);
        stretchNote.setTextSize(11f);
        stretchNote.setPadding(0, (int) dp(4), 0, (int) dp(8));
        resCard.addView(stretchNote, matchParent());

        LinearLayout stretchBox = new LinearLayout(this);
        stretchBox.setOrientation(LinearLayout.VERTICAL);
        stretchBox.setVisibility(stretchEnabled ? View.VISIBLE : View.GONE);
        resCard.addView(stretchBox, matchParent());

        ChipRow stretchChips = addChipRow(stretchBox, STRETCH_LABELS, stretchPreset, index -> {
            stretchPreset = index;
            updateStretchFieldsVisibility();
        });
        stretchChips.setSelected(stretchPreset);

        LinearLayout stretchDims = new LinearLayout(this);
        stretchDims.setOrientation(LinearLayout.HORIZONTAL);
        stretchBox.addView(stretchDims, matchParent());
        LinearLayout.LayoutParams dimsLp = (LinearLayout.LayoutParams) stretchDims.getLayoutParams();
        dimsLp.topMargin = (int) dp(10);

        stretchWidthEdit = styledEdit(getPrefs().getString(PREF_STRETCH_CUSTOM_WIDTH, "1024"), "Width", true);
        stretchWidthEdit.setInputType(InputType.TYPE_CLASS_NUMBER);
        stretchDims.addView(stretchWidthEdit, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

        stretchHeightEdit = styledEdit(getPrefs().getString(PREF_STRETCH_CUSTOM_HEIGHT, "768"), "Height", true);
        stretchHeightEdit.setInputType(InputType.TYPE_CLASS_NUMBER);
        LinearLayout.LayoutParams shLp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        shLp.leftMargin = (int) dp(8);
        stretchDims.addView(stretchHeightEdit, shLp);

        stretchSwitch.setOnCheckedChangeListener((buttonView, isChecked) -> {
            stretchEnabled = isChecked;
            stretchBox.setVisibility(isChecked ? View.VISIBLE : View.GONE);
            getPrefs().edit().putBoolean(PREF_STRETCH_ENABLED, isChecked).apply();
        });
        updateStretchFieldsVisibility();

        // ---- Experimental ------------------------------------------------
        LinearLayout expCard = card();
        contentRoot.addView(expCard, matchParent());
        ((LinearLayout.LayoutParams) expCard.getLayoutParams()).bottomMargin = (int) dp(12);
        expCard.addView(sectionLabel("EXPERIMENTAL"));
        TextView expNote = new TextView(this);
        expNote.setText("These options are passed to the engine at launch.");
        expNote.setTextColor(onSurfaceVariant);
        expNote.setTextSize(11f);
        expNote.setPadding(0, (int) dp(4), 0, (int) dp(8));
        expCard.addView(expNote, matchParent());

        addSwitchRow(expCard, "Gyroscope aiming", "Tilt the phone to aim while playing. Also toggled by the GYRO touch button.", PREF_GYRO, true);
        gyroSensEdit = addEditRow(expCard, "Gyroscope sensitivity", "1.0", PREF_GYRO_SENS, "1.0");
        gyroSensEdit.setInputType(InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_FLAG_DECIMAL);

        addSwitchRow(expCard, "Unlock FPS (disable VSync)", "Turns off swap interval so the GPU can run frames as fast as possible.", PREF_UNCAPPED_FPS, false);
        addSwitchRow(expCard, "Show FPS counter", "Displays the engine frame rate on screen (cl_showfps 1).", PREF_SHOW_FPS, false);
        addSwitchRow(expCard, "Disable PVS culling", "r_novis 1 — renders more of the map; can help custom maps but is slower.", PREF_R_NOVIS, false);
        addSwitchRow(expCard, "Raw input", "m_rawinput 1 — bypasses OS mouse acceleration.", PREF_RAW_INPUT, true);

        touchSensEdit = addEditRow(expCard, "Touch look sensitivity", "1.0", PREF_TOUCH_SENS, "1.0");
        touchSensEdit.setInputType(InputType.TYPE_CLASS_NUMBER | InputType.TYPE_NUMBER_FLAG_DECIMAL);
        addSwitchRow(expCard, "Invert touch Y axis", "Reverse vertical swipe direction for aiming.", PREF_TOUCH_INVERT, false);

        // ---- Custom touch buttons ---------------------------------------
        LinearLayout touchCard = card();
        contentRoot.addView(touchCard, matchParent());
        ((LinearLayout.LayoutParams) touchCard.getLayoutParams()).bottomMargin = (int) dp(12);
        touchCard.addView(sectionLabel("CUSTOM TOUCH BUTTONS"));
        TextView touchNote = new TextView(this);
        touchNote.setText("Add any console command or cvar as a touch button. Examples: +duck, drop, +use, +reload, nightvision, toggleconsole.\nHold mode: sends the command on press and the opposite (-cmd) on release for +commands.\nToggle mode: +duck → press once to hold crouch, press again to release.");
        touchNote.setTextColor(onSurfaceVariant);
        touchNote.setTextSize(11f);
        touchNote.setPadding(0, (int) dp(4), 0, (int) dp(8));
        touchCard.addView(touchNote, matchParent());

        LinearLayout presets = new LinearLayout(this);
        presets.setOrientation(LinearLayout.HORIZONTAL);
        touchCard.addView(presets, matchParent());
        String[] quickLabels = { "+duck", "drop", "+use", "nightvision" };
        for (String quick : quickLabels) {
            Button qb = smallChip(quick);
            qb.setOnClickListener(v -> fillCustomButton(quick));
            LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
            if (presets.getChildCount() > 0) {
                lp.leftMargin = (int) dp(4);
            }
            presets.addView(qb, lp);
        }

        customLabelEdit = styledEdit("", "Button label (e.g. DUCK)", true);
        touchCard.addView(customLabelEdit, matchParent());
        ((LinearLayout.LayoutParams) customLabelEdit.getLayoutParams()).topMargin = (int) dp(8);
        customCommandEdit = styledEdit("", "Command / cvar (e.g. +duck, drop)", true);
        touchCard.addView(customCommandEdit, matchParent());
        ((LinearLayout.LayoutParams) customCommandEdit.getLayoutParams()).topMargin = (int) dp(8);

        customToggleSwitch = new Switch(this);
        customToggleSwitch.setText("Toggle mode (press once = ON, press again = OFF)");
        customToggleSwitch.setTextColor(onSurface);
        customToggleSwitch.setTextSize(12f);
        touchCard.addView(customToggleSwitch, matchParent());
        ((LinearLayout.LayoutParams) customToggleSwitch.getLayoutParams()).topMargin = (int) dp(4);

        Button addCustom = tonalButton("ADD TOUCH BUTTON", true);
        addCustom.setOnClickListener(v -> addCustomButtonFromFields());
        touchCard.addView(addCustom, matchParent());
        ((LinearLayout.LayoutParams) addCustom.getLayoutParams()).topMargin = (int) dp(8);

        customListContainer = new LinearLayout(this);
        customListContainer.setOrientation(LinearLayout.VERTICAL);
        touchCard.addView(customListContainer, matchParent());
        ((LinearLayout.LayoutParams) customListContainer.getLayoutParams()).topMargin = (int) dp(10);
        rebuildCustomButtonList();

        // ---- Startup commands -------------------------------------------
        LinearLayout commandsCard = card();
        contentRoot.addView(commandsCard, matchParent());
        ((LinearLayout.LayoutParams) commandsCard.getLayoutParams()).bottomMargin = (int) dp(12);
        commandsCard.addView(sectionLabel("STARTUP COMMANDS"));
        commandsEdit = styledEdit(getPrefs().getString(PREF_STARTUP_COMMANDS, DEFAULT_STARTUP_COMMANDS),
                "map de_dust2\nsv_cheats 1", false);
        commandsEdit.setInputType(InputType.TYPE_CLASS_TEXT
                | InputType.TYPE_TEXT_FLAG_MULTI_LINE
                | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        commandsEdit.setSingleLine(false);
        commandsEdit.setLines(4);
        commandsEdit.setGravity(Gravity.TOP | Gravity.START);
        commandsCard.addView(commandsEdit, matchParent());
        ((LinearLayout.LayoutParams) commandsEdit.getLayoutParams()).topMargin = (int) dp(8);
        TextView commandsNote = new TextView(this);
        commandsNote.setText("One command per line. Executed after the engine loads. Launcher settings above are applied automatically.");
        commandsNote.setTextColor(onSurfaceVariant);
        commandsNote.setTextSize(11f);
        commandsNote.setPadding(0, (int) dp(6), 0, 0);
        commandsCard.addView(commandsNote, matchParent());

        // ---- Storage & diagnostics --------------------------------------
        LinearLayout diagCard = card();
        contentRoot.addView(diagCard, matchParent());
        diagCard.addView(sectionLabel("STORAGE & DIAGNOSTICS"));

        Button allFiles = tonalButton(getString(R.string.grant_all_files), false);
        allFiles.setOnClickListener(v -> openAllFilesSettings());
        diagCard.addView(allFiles, matchParent());
        ((LinearLayout.LayoutParams) allFiles.getLayoutParams()).topMargin = (int) dp(8);

        Button legacy = tonalButton(getString(R.string.grant_legacy), false);
        legacy.setOnClickListener(v -> requestStorageAccessIfNeeded());
        diagCard.addView(legacy, matchParent());
        ((LinearLayout.LayoutParams) legacy.getLayoutParams()).topMargin = (int) dp(8);

        Button debugLog = tonalButton("VIEW DEBUG LOG", false);
        debugLog.setOnClickListener(v -> showDebugLog());
        diagCard.addView(debugLog, matchParent());
        ((LinearLayout.LayoutParams) debugLog.getLayoutParams()).topMargin = (int) dp(8);

        Button exportLog = tonalButton("EXPORT DEBUG LOG TO FILE", false);
        exportLog.setOnClickListener(v -> exportDebugLog());
        diagCard.addView(exportLog, matchParent());
        ((LinearLayout.LayoutParams) exportLog.getLayoutParams()).topMargin = (int) dp(8);

        TextView note = new TextView(this);
        note.setText(R.string.launcher_note);
        note.setTextColor(onSurfaceVariant);
        note.setTextSize(11f);
        note.setPadding(0, (int) dp(8), 0, 0);
        diagCard.addView(note, matchParent());
    }

    private void updateStretchFieldsVisibility() {
        int vis = stretchPreset == 4 ? View.VISIBLE : View.GONE;
        if (stretchWidthEdit != null) {
            stretchWidthEdit.setVisibility(vis);
        }
        if (stretchHeightEdit != null) {
            stretchHeightEdit.setVisibility(vis);
        }
    }

    private void addSwitchRow(LinearLayout card, String titleText, String descText, String key, boolean def) {
        SharedPreferences prefs = getPrefs();
        Switch sw = new Switch(this);
        sw.setText(titleText);
        sw.setTextColor(onSurface);
        sw.setTextSize(14f);
        sw.setTypeface(Typeface.DEFAULT_BOLD);
        sw.setChecked(prefs.getBoolean(key, def));
        sw.setOnCheckedChangeListener((buttonView, isChecked) ->
                getPrefs().edit().putBoolean(key, isChecked).apply());
        LinearLayout.LayoutParams lp = matchParent();
        lp.topMargin = (int) dp(8);
        card.addView(sw, lp);

        TextView desc = new TextView(this);
        desc.setText(descText);
        desc.setTextColor(onSurfaceVariant);
        desc.setTextSize(11f);
        desc.setPadding((int) dp(4), 0, (int) dp(4), (int) dp(4));
        card.addView(desc, matchParent());
    }

    private EditText addEditRow(LinearLayout card, String labelText, String hintText, String key, String def) {
        TextView label = new TextView(this);
        label.setText(labelText);
        label.setTextColor(onSurface);
        label.setTextSize(13f);
        label.setTypeface(Typeface.DEFAULT_BOLD);
        label.setPadding((int) dp(2), (int) dp(10), 0, 0);
        card.addView(label, matchParent());

        EditText edit = styledEdit(getPrefs().getString(key, def), hintText, true);
        card.addView(edit, matchParent());
        LinearLayout.LayoutParams lp = (LinearLayout.LayoutParams) edit.getLayoutParams();
        lp.topMargin = (int) dp(6);
        return edit;
    }

    private LinearLayout card() {
        LinearLayout card = new LinearLayout(this);
        card.setOrientation(LinearLayout.VERTICAL);
        card.setBackground(rounded(surfaceContainer, outline, 24f, 1f));
        card.setPadding((int) dp(16), (int) dp(16), (int) dp(16), (int) dp(16));
        return card;
    }

    private TextView sectionLabel(String text) {
        TextView label = new TextView(this);
        label.setText(text);
        label.setTextColor(primary);
        label.setTextSize(11f);
        label.setTypeface(Typeface.DEFAULT_BOLD);
        label.setLetterSpacing(0.12f);
        return label;
    }

    private EditText styledEdit(String value, String hint, boolean singleLine) {
        EditText edit = new EditText(this);
        edit.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
        edit.setSingleLine(singleLine);
        edit.setHint(hint);
        edit.setHintTextColor(onSurfaceVariant);
        edit.setTextColor(onSurface);
        edit.setTextSize(14f);
        edit.setText(value);
        edit.setPadding((int) dp(12), (int) dp(10), (int) dp(12), (int) dp(10));
        edit.setBackground(rounded(surface, outline, 14f, 1f));
        return edit;
    }

    private Button tonalButton(String text, boolean filled) {
        Button b = new Button(this);
        b.setText(text);
        b.setAllCaps(false);
        b.setTextSize(14f);
        b.setTypeface(Typeface.DEFAULT_BOLD);
        b.setMinHeight((int) dp(48));
        b.setGravity(Gravity.CENTER);
        b.setTextColor(filled ? onPrimary : primary);
        b.setBackground(rounded(filled ? primary : surfaceContainer,
                filled ? primary : outline, 22f, filled ? 0f : 1f));
        b.setPadding((int) dp(14), 0, (int) dp(14), 0);
        return b;
    }

    private Button smallChip(String text) {
        Button b = new Button(this);
        b.setText(text);
        b.setAllCaps(false);
        b.setTextSize(11f);
        b.setTypeface(Typeface.DEFAULT_BOLD);
        b.setMinHeight((int) dp(38));
        b.setMinimumWidth(0);
        b.setPadding((int) dp(6), 0, (int) dp(6), 0);
        b.setTextColor(primary);
        b.setBackground(rounded(surface, outline, 14f, 1f));
        return b;
    }

    private LinearLayout.LayoutParams matchParent() {
        return new LinearLayout.LayoutParams(
                ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
    }

    private class ChipRow {
        final LinearLayout row = new LinearLayout(RegsActivity.this);
        final Button[] buttons;
        int selected;

        ChipRow(String[] labels, int initial, IntCallback callback) {
            buttons = new Button[labels.length];
            row.setOrientation(LinearLayout.HORIZONTAL);
            selected = initial;
            for (int i = 0; i < labels.length; i++) {
                final int index = i;
                Button b = smallChip(labels[i]);
                b.setOnClickListener(v -> {
                    setSelected(index);
                    callback.run(index);
                });
                LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(
                        ViewGroup.LayoutParams.WRAP_CONTENT, ViewGroup.LayoutParams.WRAP_CONTENT);
                if (i > 0) {
                    lp.leftMargin = (int) dp(6);
                }
                row.addView(b, lp);
                buttons[i] = b;
            }
            style();
        }

        void setSelected(int index) {
            if (index < 0 || index >= buttons.length) {
                return;
            }
            selected = index;
            style();
        }

        void style() {
            for (int i = 0; i < buttons.length; i++) {
                boolean on = (i == selected);
                buttons[i].setTextColor(on ? onPrimary : primary);
                buttons[i].setBackground(rounded(on ? primary : surface,
                        on ? primary : outline, 14f, 1f));
            }
        }
    }

    private ChipRow addChipRow(LinearLayout parent, String[] labels, int initial, IntCallback callback) {
        ChipRow chips = new ChipRow(labels, initial, callback);
        HorizontalScrollView hsv = new HorizontalScrollView(this);
        hsv.setHorizontalScrollBarEnabled(false);
        hsv.addView(chips.row);
        parent.addView(hsv, matchParent());
        return chips;
    }

    // ---------------------------------------------------------------------
    // Custom touch button persistence / UI
    // ---------------------------------------------------------------------

    private File customButtonsFile() {
        return new File(getFilesDir(), "touchbuttons.cfg");
    }

    private void loadCustomButtons() {
        customButtons.clear();
        File file = customButtonsFile();
        if (!file.isFile()) {
            return;
        }
        BufferedReader reader = null;
        try {
            reader = new BufferedReader(new InputStreamReader(new FileInputStream(file), "UTF-8"));
            String line;
            while ((line = reader.readLine()) != null) {
                line = line.trim();
                if (line.isEmpty() || line.startsWith("#")) {
                    continue;
                }
                String[] parts = line.split("\\|", -1);
                if (parts.length < 2) {
                    continue;
                }
                String label = parts[0].trim();
                String command = parts[1].trim();
                if (label.isEmpty() || command.isEmpty()) {
                    continue;
                }
                CustomButton cb = new CustomButton();
                cb.label = label;
                cb.command = command;
                cb.toggle = parts.length >= 3 && parts[2].trim().equalsIgnoreCase("toggle");
                customButtons.add(cb);
            }
        } catch (Exception e) {
            Log.w(TAG, "Could not read touchbuttons.cfg", e);
        } finally {
            if (reader != null) {
                try {
                    reader.close();
                } catch (IOException ignored) {
                }
            }
        }
    }

    private void saveCustomButtons() {
        File file = customButtonsFile();
        FileOutputStream out = null;
        try {
            out = new FileOutputStream(file);
            StringBuilder sb = new StringBuilder();
            sb.append("# regoldsrc custom touch buttons v1\n");
            sb.append("# Label|console command|hold\n# Label|console command|toggle\n");
            for (CustomButton cb : customButtons) {
                sb.append(cb.label.replace('|', '/')).append('|')
                        .append(cb.command.replace('|', '/')).append('|')
                        .append(cb.toggle ? "toggle" : "hold").append('\n');
            }
            out.write(sb.toString().getBytes("UTF-8"));
            out.flush();
        } catch (IOException e) {
            Log.w(TAG, "Could not write touchbuttons.cfg", e);
        } finally {
            if (out != null) {
                try {
                    out.close();
                } catch (IOException ignored) {
                }
            }
        }
    }

    private void fillCustomButton(String command) {
        if (customCommandEdit != null) {
            customCommandEdit.setText(command);
        }
        if (customLabelEdit != null) {
            String label = command;
            if (label.startsWith("+") || label.startsWith("-")) {
                label = label.substring(1);
            }
            customLabelEdit.setText(label.toUpperCase());
        }
        if (customToggleSwitch != null) {
            customToggleSwitch.setChecked(command.startsWith("+"));
        }
    }

    private void addCustomButtonFromFields() {
        String label = customLabelEdit == null ? "" : customLabelEdit.getText().toString().trim();
        String command = customCommandEdit == null ? "" : customCommandEdit.getText().toString().trim();
        if (label.isEmpty() || command.isEmpty()) {
            Toast.makeText(this, "Enter a label and a command/cvar.", Toast.LENGTH_SHORT).show();
            return;
        }
        if (customButtons.size() >= 12) {
            Toast.makeText(this, "Maximum 12 custom buttons.", Toast.LENGTH_SHORT).show();
            return;
        }
        if (label.length() > 12) {
            label = label.substring(0, 12);
        }
        if (command.length() > 90) {
            command = command.substring(0, 90);
        }
        CustomButton cb = new CustomButton();
        cb.label = label.toUpperCase();
        cb.command = command;
        cb.toggle = customToggleSwitch != null && customToggleSwitch.isChecked();
        customButtons.add(cb);
        saveCustomButtons();
        if (customLabelEdit != null) {
            customLabelEdit.setText("");
        }
        if (customCommandEdit != null) {
            customCommandEdit.setText("");
        }
        rebuildCustomButtonList();
        Toast.makeText(this, "Added touch button: " + cb.label, Toast.LENGTH_SHORT).show();
    }

    private void rebuildCustomButtonList() {
        if (customListContainer == null) {
            return;
        }
        customListContainer.removeAllViews();
        if (customButtons.isEmpty()) {
            TextView empty = new TextView(this);
            empty.setText("No custom buttons yet. They appear on the left side above the movement pad and can be moved in the LAYOUT editor.");
            empty.setTextColor(onSurfaceVariant);
            empty.setTextSize(11f);
            customListContainer.addView(empty, matchParent());
            return;
        }
        for (int i = 0; i < customButtons.size(); i++) {
            final int index = i;
            CustomButton cb = customButtons.get(i);
            LinearLayout row = new LinearLayout(this);
            row.setOrientation(LinearLayout.HORIZONTAL);
            row.setGravity(Gravity.CENTER_VERTICAL);
            row.setPadding((int) dp(8), (int) dp(6), (int) dp(4), (int) dp(6));
            row.setBackground(rounded(surface, outline, 12f, 1f));

            TextView info = new TextView(this);
            info.setText(cb.label + "  →  " + cb.command + (cb.toggle ? "  [toggle]" : "  [hold]"));
            info.setTextColor(onSurface);
            info.setTextSize(12f);
            row.addView(info, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));

            Button del = smallChip("DELETE");
            del.setTextColor(Color.rgb(255, 120, 120));
            del.setMinHeight((int) dp(32));
            del.setOnClickListener(v -> {
                customButtons.remove(index);
                saveCustomButtons();
                rebuildCustomButtonList();
            });
            row.addView(del);

            LinearLayout.LayoutParams lp = matchParent();
            lp.topMargin = (int) dp(6);
            customListContainer.addView(row, lp);
        }
    }

    // ---------------------------------------------------------------------
    // Settings persistence
    // ---------------------------------------------------------------------

    private SharedPreferences getPrefs() {
        return getSharedPreferences(PREFS, MODE_PRIVATE);
    }

    private void loadSettings() {
        SharedPreferences prefs = getPrefs();
        renderMode = prefs.getInt(PREF_RENDER_MODE, 1);
        if (renderMode < 0 || renderMode >= RES_LABELS.length) {
            renderMode = 1;
        }
        stretchEnabled = prefs.getBoolean(PREF_STRETCH_ENABLED, false);
        stretchPreset = prefs.getInt(PREF_STRETCH_PRESET, 1);
        if (stretchPreset < 0 || stretchPreset >= STRETCH_LABELS.length) {
            stretchPreset = 1;
        }
    }

    private void saveSettings() {
        SharedPreferences.Editor e = getPrefs().edit();
        if (pathEdit != null) {
            e.putString(PREF_PATH, pathEdit.getText().toString().trim());
        }
        if (commandsEdit != null) {
            e.putString(PREF_STARTUP_COMMANDS, commandsEdit.getText().toString());
        }
        e.putInt(PREF_RENDER_MODE, renderMode);
        if (customHeightEdit != null) {
            e.putString(PREF_RENDER_CUSTOM_HEIGHT, customHeightEdit.getText().toString().trim());
        }
        e.putBoolean(PREF_STRETCH_ENABLED, stretchEnabled);
        e.putInt(PREF_STRETCH_PRESET, stretchPreset);
        if (stretchWidthEdit != null) {
            e.putString(PREF_STRETCH_CUSTOM_WIDTH, stretchWidthEdit.getText().toString().trim());
        }
        if (stretchHeightEdit != null) {
            e.putString(PREF_STRETCH_CUSTOM_HEIGHT, stretchHeightEdit.getText().toString().trim());
        }
        if (gyroSensEdit != null) {
            e.putString(PREF_GYRO_SENS, gyroSensEdit.getText().toString().trim());
        }
        if (touchSensEdit != null) {
            e.putString(PREF_TOUCH_SENS, touchSensEdit.getText().toString().trim());
        }
        if (treeUri != null) {
            e.putString(PREF_TREE, treeUri);
        }
        e.apply();
    }

    private static int parseIntOr(String text, int fallback) {
        try {
            return Integer.parseInt(text.trim());
        } catch (Exception e) {
            return fallback;
        }
    }

    private static float parseFloatOr(String text, float fallback) {
        try {
            return Float.parseFloat(text.trim().replace(',', '.'));
        } catch (Exception e) {
            return fallback;
        }
    }

    private int getRenderHeight() {
        if (renderMode >= 0 && renderMode < RES_HEIGHTS.length) {
            return RES_HEIGHTS[renderMode];
        }
        String raw = customHeightEdit != null ? customHeightEdit.getText().toString()
                : getPrefs().getString(PREF_RENDER_CUSTOM_HEIGHT, "600");
        int h = parseIntOr(raw, 600);
        if (h < 240) {
            h = 240;
        }
        if (h > 4096) {
            h = 4096;
        }
        return h;
    }

    private int getStretchWidth() {
        if (stretchPreset >= 0 && stretchPreset < STRETCH_W.length) {
            return STRETCH_W[stretchPreset];
        }
        String raw = stretchWidthEdit != null ? stretchWidthEdit.getText().toString()
                : getPrefs().getString(PREF_STRETCH_CUSTOM_WIDTH, "1024");
        int w = parseIntOr(raw, 1024);
        return Math.max(160, Math.min(4096, w));
    }

    private int getStretchHeight() {
        if (stretchPreset >= 0 && stretchPreset < STRETCH_H.length) {
            return STRETCH_H[stretchPreset];
        }
        String raw = stretchHeightEdit != null ? stretchHeightEdit.getText().toString()
                : getPrefs().getString(PREF_STRETCH_CUSTOM_HEIGHT, "768");
        int h = parseIntOr(raw, 768);
        return Math.max(120, Math.min(4096, h));
    }

    private String buildStartupCommandsForLaunch() {
        SharedPreferences prefs = getPrefs();
        String base = commandsEdit != null ? commandsEdit.getText().toString()
                : prefs.getString(PREF_STARTUP_COMMANDS, DEFAULT_STARTUP_COMMANDS);
        StringBuilder sb = new StringBuilder(base == null ? "" : base.trim());
        appendCommand(sb, "gyro " + (prefs.getBoolean(PREF_GYRO, true) ? "1" : "0"));
        String gyroSens = gyroSensEdit != null ? gyroSensEdit.getText().toString()
                : prefs.getString(PREF_GYRO_SENS, "1.0");
        appendCommand(sb, "gyro_sens " + parseFloatOr(gyroSens, 1.0f));
        appendCommand(sb, "gl_vsync " + (prefs.getBoolean(PREF_UNCAPPED_FPS, false) ? "0" : "1"));
        appendCommand(sb, "cl_showfps " + (prefs.getBoolean(PREF_SHOW_FPS, false) ? "1" : "0"));
        appendCommand(sb, "r_novis " + (prefs.getBoolean(PREF_R_NOVIS, false) ? "1" : "0"));
        appendCommand(sb, "m_rawinput " + (prefs.getBoolean(PREF_RAW_INPUT, true) ? "1" : "0"));
        String touchSens = touchSensEdit != null ? touchSensEdit.getText().toString()
                : prefs.getString(PREF_TOUCH_SENS, "1.0");
        appendCommand(sb, "touch_look_sens " + parseFloatOr(touchSens, 1.0f));
        appendCommand(sb, "touch_invert_y " + (prefs.getBoolean(PREF_TOUCH_INVERT, false) ? "1" : "0"));
        return sb.toString();
    }

    private static void appendCommand(StringBuilder sb, String cmd) {
        if (sb.length() > 0 && sb.charAt(sb.length() - 1) != '\n') {
            sb.append('\n');
        }
        sb.append(cmd).append('\n');
    }

    // ---------------------------------------------------------------------
    // Launch
    // ---------------------------------------------------------------------

    private void launchEngine(String gameDir) {
        saveSettings();
        saveCustomButtons();
        String rawPath = getCurrentPath();
        String path = normalizeBasePath(rawPath);
        if (pathEdit != null) {
            pathEdit.setText(path);
        }
        if (path.isEmpty()) {
            Toast.makeText(this, "Open Settings and choose your game folder first.", Toast.LENGTH_LONG).show();
            if (currentTab == TAB_HOME) {
                showTab(TAB_SETTINGS);
            }
            return;
        }
        String problem = gameAssetsProblem(path);
        if (problem != null) {
            Toast.makeText(this, problem, Toast.LENGTH_LONG).show();
            if (statusView != null) {
                statusView.setText(problem);
            }
            return;
        }
        if (!isGameInstalled(path, gameDir)) {
            Toast.makeText(this, "This folder does not contain " + gameDir + "/liblist.gam.\nChoose the folder that has both valve/ and cstrike/.",
                    Toast.LENGTH_LONG).show();
            return;
        }
        warnIfGfxMissing(path);

        getPrefs().edit()
                .putString(PREF_GAME_DIR, gameDir)
                .putString(PREF_PATH, path)
                .apply();

        boolean stretch = getPrefs().getBoolean(PREF_STRETCH_ENABLED, false);
        int renderW = 0;
        int renderH = getRenderHeight();
        if (stretch) {
            renderW = getStretchWidth();
            renderH = getStretchHeight();
        }

        Intent intent = new Intent(this, EngineActivity.class);
        intent.putExtra(EXTRA_GAME_PATH, path);
        intent.putExtra(EXTRA_GAME_DIR, gameDir);
        intent.putExtra(EXTRA_STARTUP_COMMANDS, buildStartupCommandsForLaunch());
        intent.putExtra(EXTRA_RENDER_WIDTH, renderW);
        intent.putExtra(EXTRA_RENDER_HEIGHT, renderH);
        intent.putExtra(EXTRA_STRETCH_MODE, stretch ? 1 : 0);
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
        if (new File(root, "valve/liblist.gam").isFile() || new File(root, "cstrike/liblist.gam").isFile()) {
            return null;
        }
        return "Choose the parent folder that contains valve/ and cstrike/ (for example .../GoldSource), not valve/ itself.";
    }

    private String gameAssetsWarning(String basePath) {
        File root = new File(basePath);
        if (!root.isDirectory()) {
            return null;
        }
        boolean anyGfx = new File(root, "valve/gfx.wad").isFile()
                || new File(root, "cstrike/gfx.wad").isFile()
                || new File(root, "gfx.wad").isFile();
        if (anyGfx) {
            return null;
        }
        return getString(R.string.warning_missing_gfx,
                new File(root, "valve/gfx.wad").getAbsolutePath());
    }

    private void warnIfGfxMissing(String basePath) {
        String warning = gameAssetsWarning(basePath);
        if (warning == null) {
            return;
        }
        Log.w(TAG, warning);
        Toast.makeText(this, warning, Toast.LENGTH_LONG).show();
    }

    // ---------------------------------------------------------------------
    // Debug log
    // ---------------------------------------------------------------------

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

    private File engineLogFile() {
        return new File(getFilesDir(), "regoldsrc.log");
    }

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
                saveSelection(path, treeUri);
                if (pathEdit != null) {
                    pathEdit.setText(path);
                }
                updateStatus();
                if (currentTab == TAB_HOME) {
                    showTab(TAB_HOME);
                }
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

    private static final class EnvironmentCompat {
        static String externalStorage() {
            return Environment.getExternalStorageDirectory().getAbsolutePath();
        }
    }

    // ---------------------------------------------------------------------
    // Preferences / permissions
    // ---------------------------------------------------------------------

    private void restoreSelection() {
        SharedPreferences prefs = getPrefs();
        String path = prefs.getString(PREF_PATH, "");
        treeUri = prefs.getString(PREF_TREE, null);
        if (pathEdit != null && !path.isEmpty()) {
            pathEdit.setText(path);
        }
    }

    private void saveSelection(String path, String uri) {
        SharedPreferences.Editor e = getPrefs().edit();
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
            if (homeSummary != null) {
                refreshHomeSummary();
            }
            return;
        }
        String path = pathEdit == null ? getPrefs().getString(PREF_PATH, "") : pathEdit.getText().toString().trim();
        StringBuilder b = new StringBuilder();
        b.append("Path: ").append(path.isEmpty() ? "none" : path);
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.R) {
            b.append('\n').append("All-files access: ")
                    .append(Environment.isExternalStorageManager() ? "granted" : "not granted");
        } else {
            boolean read = checkSelfPermission(Manifest.permission.READ_EXTERNAL_STORAGE)
                    == PackageManager.PERMISSION_GRANTED;
            boolean write = checkSelfPermission(Manifest.permission.WRITE_EXTERNAL_STORAGE)
                    == PackageManager.PERMISSION_GRANTED;
            b.append('\n').append("Legacy storage: ")
                    .append((read && write) ? "granted" : "not granted");
        }
        b.append('\n').append("Saved tree permission: ")
                .append(hasTreePermission() ? "granted" : "none");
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
    protected void onPause() {
        super.onPause();
        if (currentTab == TAB_SETTINGS) {
            saveSettings();
        }
        saveCustomButtons();
    }

    @Override
    protected void onResume() {
        super.onResume();
        updateStatus();
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_DRAWS_SYSTEM_BAR_BACKGROUNDS);
    }
}
