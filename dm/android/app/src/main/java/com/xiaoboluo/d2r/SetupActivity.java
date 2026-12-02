package com.xiaoboluo.d2r;

// Pantalla «Preparar el juego» (equivale a «Preparar el juego» del launcher de Linux): eliges tus 4 archivos —juego base .nsp,
// actualización 1.0.35.0 .nsp, DLC Reign of the Warlock .nsp y prod.keys—, se reconocen por dentro (da igual el nombre o el orden) y
// SetupService extrae y prepara el juego en el teléfono. Si ya se extrajo antes (p. ej. tras actualizar la app), solo rehace el paquete.
// "Prepare the game" screen: pick your 4 files (base .nsp, 1.0.35.0 update .nsp, Reign of the Warlock DLC .nsp, prod.keys); they are
// recognised from their contents and SetupService extracts and prepares the game on the phone.

import android.app.Activity;
import android.content.Intent;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.os.ParcelFileDescriptor;
import android.provider.OpenableColumns;
import android.database.Cursor;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.ProgressBar;
import android.widget.ScrollView;
import android.widget.TextView;
import java.util.ArrayList;
import java.util.List;

public class SetupActivity extends Activity {
    private static final int PICK = 41;
    private static final int RED = 0xffc0392b, BG = 0xff120d0b, PANEL = 0xff1e1714, TEXT = 0xffeadfd6, DIM = 0xff9c8f86, OK = 0xff7fd07f, BAD = 0xffe0705f;
    private static final String[] ROLES = {SetupService.BASE, SetupService.UPDATE, SetupService.DLC, SetupService.KEYS};

    private SharedPreferences sp;
    private LinearLayout rows, progressPanel;
    private TextView status, phaseText, detailText;
    private ProgressBar bar;
    private Button pick, go, cancel, play;
    private final Handler ui = new Handler(Looper.getMainLooper());
    private final Runnable poll = new Runnable() { @Override public void run() { showProgress(); ui.postDelayed(this, 400); } };
    private volatile boolean probing;

    private static String t(String s, String e) { return SetupService.t(s, e); }

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        sp = getSharedPreferences(SetupService.PREFS, MODE_PRIVATE);
        setContentView(build());
        WindowInsetsController c = getWindow().getInsetsController();
        if (c != null) { c.hide(WindowInsets.Type.systemBars()); c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE); }
        if (checkSelfPermission("android.permission.POST_NOTIFICATIONS") != android.content.pm.PackageManager.PERMISSION_GRANTED)
            requestPermissions(new String[]{"android.permission.POST_NOTIFICATIONS"}, 1);
        refreshRows();
    }

    @Override protected void onResume() { super.onResume(); ui.post(poll); }
    @Override protected void onPause() { ui.removeCallbacks(poll); super.onPause(); }

    private int dp(int v) { return Math.round(v * getResources().getDisplayMetrics().density); }

    private TextView label(String s, int sp, int color, boolean bold) {
        TextView v = new TextView(this); v.setText(s); v.setTextSize(sp); v.setTextColor(color);
        if (bold) v.setTypeface(Typeface.DEFAULT_BOLD);
        return v;
    }

    private Button button(String s, boolean primary) {
        Button v = new Button(this); v.setText(s); v.setTextSize(18); v.setAllCaps(false); v.setTextColor(Color.WHITE);
        GradientDrawable g = new GradientDrawable(); g.setCornerRadius(dp(10)); g.setColor(primary ? RED : 0xff3a2c26);
        v.setBackground(g);
        v.setOnFocusChangeListener((view, focus) -> g.setStroke(dp(3), focus ? 0xffffd27f : 0x00000000));
        v.setPadding(dp(18), dp(10), dp(18), dp(10));
        return v;
    }

    private LinearLayout panel() {
        LinearLayout p = new LinearLayout(this); p.setOrientation(LinearLayout.VERTICAL); p.setPadding(dp(16), dp(12), dp(16), dp(12));
        GradientDrawable g = new GradientDrawable(); g.setCornerRadius(dp(12)); g.setColor(PANEL); p.setBackground(g);
        return p;
    }

    private static LinearLayout.LayoutParams gap(int top) { LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2); lp.topMargin = top; return lp; }

    private View build() {
        ScrollView scroll = new ScrollView(this); scroll.setBackgroundColor(BG); scroll.setFillViewport(true);
        LinearLayout root = new LinearLayout(this); root.setOrientation(LinearLayout.VERTICAL); root.setPadding(dp(32), dp(20), dp(32), dp(20));
        scroll.addView(root);
        root.addView(label(t("Preparar el juego", "Prepare the game"), 28, TEXT, true));
        boolean again = SetupService.extracted(this);
        root.addView(label(again
            ? t("Tus archivos del juego ya están extraídos. Esta versión de la app necesita rehacer el paquete del juego (unos minutos); no hace falta volver a elegir los .nsp.",
                "Your game files are already extracted. This app version needs to rebuild the game pack (a few minutes); no need to pick the .nsp files again.")
            : t("D2R Vortex no incluye nada del juego. Elige estos 4 archivos sacados de TU Switch (puedes elegirlos todos a la vez, en cualquier orden):",
                "D2R Vortex includes nothing from the game. Pick these 4 files dumped from YOUR Switch (all at once, in any order):"), 15, DIM, false), gap(dp(6)));

        LinearLayout fp = panel(); root.addView(fp, gap(dp(14)));
        rows = new LinearLayout(this); rows.setOrientation(LinearLayout.VERTICAL); fp.addView(rows);
        status = label("", 14, DIM, false); fp.addView(status, gap(dp(6)));
        LinearLayout br = new LinearLayout(this); br.setOrientation(LinearLayout.HORIZONTAL);
        pick = button(t("Elegir archivos…", "Pick files…"), !again);
        pick.setOnClickListener(v -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*").putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
            startActivityForResult(i, PICK);
        });
        br.addView(pick);
        fp.addView(br, gap(dp(10)));
        if (again) fp.setVisibility(View.GONE);

        root.addView(label(t("Hacen falta unos 10 GB libres. Tarda entre 10 y 30 minutos según el móvil; puedes salir de la app mientras (sigue en segundo plano). Nada sale de tu teléfono.",
                             "About 10 GB of free space is needed. It takes 10 to 30 minutes depending on the phone; you can leave the app meanwhile (it keeps going). Nothing leaves your phone."), 13, DIM, false), gap(dp(10)));

        go = button(again ? t("Rehacer el paquete", "Rebuild the pack") : t("Preparar el juego", "Prepare the game"), true); go.setTextSize(22);
        go.setOnClickListener(v -> { SetupService.start(this); showProgress(); });
        root.addView(go, gap(dp(14)));

        progressPanel = panel(); root.addView(progressPanel, gap(dp(14)));
        phaseText = label("", 18, TEXT, true); progressPanel.addView(phaseText);
        bar = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal); bar.setMax(100);
        bar.setProgressTintList(android.content.res.ColorStateList.valueOf(RED)); progressPanel.addView(bar, gap(dp(8)));
        detailText = label("", 13, DIM, false); progressPanel.addView(detailText, gap(dp(6)));
        cancel = button(t("Cancelar", "Cancel"), false);
        cancel.setOnClickListener(v -> SetupService.stop());
        progressPanel.addView(cancel, gap(dp(10)));
        play = button(t("Ir al launcher", "Go to the launcher"), true);
        play.setOnClickListener(v -> { startActivity(new Intent(this, LauncherActivity.class)); finish(); });
        progressPanel.addView(play, gap(dp(10)));
        progressPanel.setVisibility(View.GONE);

        Button back = button(t("Volver", "Back"), false);
        back.setOnClickListener(v -> { startActivity(new Intent(this, LauncherActivity.class)); finish(); });
        root.addView(back, gap(dp(18)));
        return scroll;
    }

    private String roleName(String role) {
        switch (role) {
            case SetupService.BASE: return t("Juego base (.nsp)", "Base game (.nsp)");
            case SetupService.UPDATE: return t("Actualización 1.0.35.0 (.nsp, v2293760)", "Update 1.0.35.0 (.nsp, v2293760)");
            case SetupService.DLC: return t("DLC Reign of the Warlock (.nsp)", "Reign of the Warlock DLC (.nsp)");
            default: return t("Tus claves (prod.keys)", "Your keys (prod.keys)");
        }
    }

    private String nameOf(Uri u) {
        try (Cursor c = getContentResolver().query(u, new String[]{OpenableColumns.DISPLAY_NAME}, null, null, null)) {
            if (c != null && c.moveToFirst()) return c.getString(0);
        } catch (Exception ignored) { }
        return u.getLastPathSegment();
    }

    private void refreshRows() {
        rows.removeAllViews();
        int have = 0;
        for (String r : ROLES) {
            String u = sp.getString(r, null), n = sp.getString(r + "_name", null);
            boolean ok = u != null;
            if (ok) have++;
            rows.addView(label((ok ? "✔  " : "✘  ") + roleName(r) + (ok && n != null ? "\n      " + n : ""), 16, ok ? OK : BAD, false), gap(dp(4)));
        }
        boolean again = SetupService.extracted(this);
        go.setEnabled(!probing && !SetupService.running && (again || have == ROLES.length));
        go.setAlpha(go.isEnabled() ? 1f : 0.5f);
    }

    @Override protected void onActivityResult(int req, int res, Intent data) {
        super.onActivityResult(req, res, data);
        if (req != PICK || res != RESULT_OK || data == null) return;
        List<Uri> uris = new ArrayList<>();
        if (data.getClipData() != null) for (int i = 0; i < data.getClipData().getItemCount(); i++) uris.add(data.getClipData().getItemAt(i).getUri());
        else if (data.getData() != null) uris.add(data.getData());
        for (Uri u : uris) {
            try { getContentResolver().takePersistableUriPermission(u, Intent.FLAG_GRANT_READ_URI_PERMISSION); } catch (SecurityException ignored) { }
        }
        probing = true; refreshRows();
        status.setTextColor(DIM); status.setText(t("Reconociendo tus archivos…", "Recognising your files…"));
        new Thread(() -> classify(uris), "d2rv-probe").start();
    }

    // Reconoce cada archivo por dentro: primero las claves (sin claves), luego los paquetes con ellas
    // Recognise each file from its contents: first the keys (without keys), then the packages with them
    private void classify(List<Uri> uris) {
        List<String> notes = new ArrayList<>();
        SharedPreferences.Editor ed = sp.edit();
        Uri keysUri = null;
        String ku = sp.getString(SetupService.KEYS, null);
        for (Uri u : uris) {
            String r = probe(u, null);
            if ("keys".equals(r)) { keysUri = u; ed.putString(SetupService.KEYS, u.toString()).putString(SetupService.KEYS + "_name", nameOf(u)); }
        }
        if (keysUri == null && ku != null) keysUri = Uri.parse(ku);
        byte[] keys = null;
        if (keysUri != null) { try { keys = SetupService.readKeys(this, keysUri); } catch (Exception e) { notes.add(t("No puedo leer el prod.keys.", "Cannot read the prod.keys.")); } }
        for (Uri u : uris) {
            if (u.equals(keysUri)) continue;
            String name = nameOf(u);
            if (keys == null) { notes.add(name + ": " + t("elige también tu prod.keys para reconocerlo.", "pick your prod.keys too to recognise it.")); continue; }
            String r = probe(u, keys);
            String role = r == null ? null : r.startsWith("base\t") ? SetupService.BASE : r.startsWith("update\t") ? SetupService.UPDATE : r.startsWith("addon\t") ? SetupService.DLC : null;
            if (role != null) ed.putString(role, u.toString()).putString(role + "_name", name);
            else notes.add(name + ": " + (r != null && r.startsWith("PB-") ? SetupService.explain(r) : t("no es un archivo de Diablo II: Resurrected.", "not a Diablo II: Resurrected file.")));
        }
        if (keys != null) java.util.Arrays.fill(keys, (byte) 0);
        ed.apply();
        ui.post(() -> {
            probing = false;
            status.setTextColor(notes.isEmpty() ? DIM : BAD);
            status.setText(notes.isEmpty() ? "" : String.join("\n", notes));
            refreshRows();
        });
    }

    private String probe(Uri u, byte[] keys) {
        try (ParcelFileDescriptor p = getContentResolver().openFileDescriptor(u, "r")) {
            if (p == null) return null;
            return PackReader.nativeProbe(p.getFd(), p.getStatSize(), keys, null);
        } catch (Exception e) { return null; }
    }

    private void showProgress() {
        SetupService.Phase ph = SetupService.phase;
        boolean visible = ph != SetupService.Phase.IDLE;
        progressPanel.setVisibility(visible ? View.VISIBLE : View.GONE);
        if (!visible) return;
        boolean active = SetupService.running;
        bar.setProgress(SetupService.percent);
        String head;
        switch (ph) {
            case CHECK: head = t("Comprobando tus archivos", "Checking your files"); break;
            case EXTRACT: head = t("Extrayendo el juego de tus .nsp", "Extracting the game from your .nsp files") + "  " + SetupService.percent + " %"; break;
            case STEPS: head = t("Preparando el juego", "Preparing the game") + "  " + SetupService.percent + " %"; break;
            case INSTALL: head = t("Colocando el juego", "Installing the game"); break;
            case DONE: head = t("¡Listo! El juego está preparado.", "Done! The game is ready."); break;
            case CANCELLED: head = t("Cancelado", "Cancelled"); break;
            default: head = t("No se pudo preparar el juego", "The game could not be prepared"); break;
        }
        phaseText.setText(head);
        detailText.setTextColor(ph == SetupService.Phase.FAILED ? BAD : DIM);
        detailText.setText(ph == SetupService.Phase.FAILED || ph == SetupService.Phase.CANCELLED ? SetupService.error : SetupService.detail);
        cancel.setVisibility(active ? View.VISIBLE : View.GONE);
        play.setVisibility(ph == SetupService.Phase.DONE ? View.VISIBLE : View.GONE);
        pick.setEnabled(!active);
        go.setVisibility(ph == SetupService.Phase.DONE ? View.GONE : View.VISIBLE);
        go.setText(ph == SetupService.Phase.FAILED || ph == SetupService.Phase.CANCELLED ? t("Reintentar (sigue donde se quedó)", "Retry (continues where it stopped)") : go.getText());
        refreshRows();
    }
}
