package tv.redvortex.inferno;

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
import java.io.File;
import java.util.ArrayList;
import java.util.List;

public class SetupActivity extends Activity {
    private static final int PICK = 41, PICK_DIR = 42;
    private static final int RED = 0xffc0392b, BG = 0xff120d0b, PANEL = 0xff1e1714, TEXT = 0xffeadfd6, DIM = 0xff9c8f86, OK = 0xff7fd07f, BAD = 0xffe0705f;
    // En este orden: primero las claves, que hacen falta para reconocer los .nsp | in this order: keys first, needed to recognise the .nsp files
    private static final String[] ROLES = {SetupService.KEYS, SetupService.BASE, SetupService.UPDATE, SetupService.DLC};
    private static final int PICK_ROLE = 50;

    private SharedPreferences sp;
    private LinearLayout rows, progressPanel, where;
    private TextView status, phaseText, detailText;
    private ProgressBar bar;
    private Button pick, go, cancel, play, freeNsp, screensOff;
    private long nspBytes = -1;
    private final Handler ui = new Handler(Looper.getMainLooper());
    private final Runnable poll = new Runnable() { @Override public void run() { showProgress(); ui.postDelayed(this, 400); } };
    private volatile boolean probing;

    private static String t(String s, String e) { return SetupService.t(s, e); }

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        Lang.init(this);
        sp = getSharedPreferences(SetupService.PREFS, MODE_PRIVATE);
        setContentView(build());
        WindowInsetsController c = getWindow().getInsetsController();
        if (c != null) { c.hide(WindowInsets.Type.systemBars()); c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE); }
        if (checkSelfPermission("android.permission.POST_NOTIFICATIONS") != android.content.pm.PackageManager.PERMISSION_GRANTED)
            requestPermissions(new String[]{"android.permission.POST_NOTIFICATIONS"}, 1);
        refreshRows();
    }

    @Override protected void onResume() { super.onResume(); if (where != null) showWhere(); ui.post(poll); }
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
            : t("VorteX Inferno no incluye nada del juego. Sigue los pasos con tus archivos sacados de TU Switch. Lo primero es tu prod.keys: sin él no se pueden reconocer los .nsp.",
                "VorteX Inferno includes nothing from the game. Follow the steps with the files dumped from YOUR Switch. Your prod.keys comes first: without it the .nsp files cannot be recognised."), 15, DIM, false), gap(dp(6)));

        LinearLayout fp = panel(); root.addView(fp, gap(dp(14)));
        rows = new LinearLayout(this); rows.setOrientation(LinearLayout.VERTICAL); fp.addView(rows);
        status = label("", 14, DIM, false); fp.addView(status, gap(dp(6)));
        LinearLayout br = new LinearLayout(this); br.setOrientation(LinearLayout.HORIZONTAL);
        pick = button(t("Atajo: elegir los 4 a la vez…", "Shortcut: pick all 4 at once…"), false);
        pick.setOnClickListener(v -> {
            Intent i = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*").addFlags(PICK_FLAGS).putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
            startActivityForResult(i, PICK);
        });
        br.addView(pick);
        fp.addView(br, gap(dp(10)));
        if (again) fp.setVisibility(View.GONE);

        // Dónde instalarlo | where to install it
        LinearLayout wp = panel(); root.addView(wp, gap(dp(12)));
        wp.addView(label(t("Paso 5/5 · Dónde instalarlo", "Step 5/5 · Where to install it"), 18, TEXT, true));
        wp.addView(label(t("Los datos del juego ocupan unos 9 GB. El paquete (~0,7 GB) va siempre en la memoria interna.",
                           "The game data takes about 9 GB. The pack (~0.7 GB) always goes on internal storage."), 13, DIM, false));
        where = new LinearLayout(this); where.setOrientation(LinearLayout.VERTICAL); wp.addView(where, gap(dp(6)));
        if (again) wp.setVisibility(View.GONE);
        showWhere();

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
        // Apagar la pantalla (o las dos, en aparatos con dos) mientras trabaja; se encienden con cualquier toque o botón del mando
        // Turn the screen(s) off while it works; any touch or controller button wakes them
        boolean two = BlackoutActivity.displayCount(this) > 1;
        screensOff = button(two ? t("Apagar las pantallas mientras tanto", "Turn the screens off meanwhile")
                                : t("Apagar la pantalla mientras tanto", "Turn the screen off meanwhile"), false);
        screensOff.setOnClickListener(v -> { if (SetupService.running) BlackoutActivity.start(this); });
        progressPanel.addView(screensOff, gap(dp(10)));
        freeNsp = button("", false);
        freeNsp.setOnClickListener(v -> confirmDeleteSources());
        progressPanel.addView(freeNsp, gap(dp(10)));
        play = button(t("Ir al launcher", "Go to the launcher"), true);
        play.setOnClickListener(v -> { startActivity(new Intent(this, LauncherActivity.class)); finish(); });
        progressPanel.addView(play, gap(dp(10)));
        progressPanel.setVisibility(View.GONE);

        Button back = button(t("Volver", "Back"), false);
        back.setOnClickListener(v -> { startActivity(new Intent(this, LauncherActivity.class)); finish(); });
        root.addView(back, gap(dp(18)));
        return scroll;
    }

    // Opciones: carpeta privada de la app en cada almacenamiento (memoria interna, tarjeta SD…) y «Otra carpeta…»
    // Options: the app's private folder on each storage volume (internal, SD card…) and "Another folder…"
    private void showWhere() {
        where.removeAllViews();
        File cur = GameSetup.dataRoot(this);
        File[] vols = getExternalFilesDirs(null);
        boolean custom = !GameSetup.privateRoot(this, cur);
        for (int i = 0; i < vols.length; i++) {
            File v = vols[i];
            if (v == null) continue;
            boolean removable = i > 0 && android.os.Environment.isExternalStorageRemovable(v);
            String name = i == 0 ? t("Memoria interna", "Internal storage") : removable ? t("Tarjeta SD", "SD card") : t("Almacenamiento ", "Storage ") + (i + 1);
            boolean sel = !custom && cur != null && cur.getAbsolutePath().equals(v.getAbsolutePath());
            Button b = button((sel ? "●  " : "○  ") + name + "  ·  " + GameSetup.gb(v.getUsableSpace()) + t(" libres", " free"), sel);
            b.setOnClickListener(x -> { sp.edit().putString(GameSetup.ROOT, v.getAbsolutePath()).apply(); showWhere(); });
            where.addView(b, gap(dp(6)));
        }
        Button other = button((custom ? "●  " + cur.getAbsolutePath() + "  ·  " + GameSetup.gb(cur.getParentFile() == null ? 0 : cur.getParentFile().getUsableSpace()) + t(" libres", " free")
                                      : "○  " + t("Otra carpeta…", "Another folder…")), custom);
        other.setOnClickListener(x -> {
            if (!android.os.Environment.isExternalStorageManager()) {
                status.setTextColor(DIM);
                status.setText(t("Para usar otra carpeta, dale a VorteX Inferno el permiso de acceso a todos los archivos y vuelve a pulsar «Otra carpeta…».",
                                 "To use another folder, give VorteX Inferno all-files access and tap \"Another folder…\" again."));
                startActivity(new Intent(android.provider.Settings.ACTION_MANAGE_APP_ALL_FILES_ACCESS_PERMISSION, Uri.parse("package:" + getPackageName())));
                return;
            }
            startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE), PICK_DIR);
        });
        where.addView(other, gap(dp(6)));
        if (custom) where.addView(label(t("Se crea la carpeta «VorteX Inferno» dentro. Esta carpeta no se borra al desinstalar la app.",
                                          "A \"VorteX Inferno\" folder is created inside. It is not removed when the app is uninstalled."), 12, DIM, false));
        else where.addView(label(t("Carpeta privada de la app: no necesita permisos; se borra si desinstalas la app.",
                                   "The app's private folder: no permissions needed; it is removed if you uninstall the app."), 12, DIM, false));
    }

    // content://…/tree/primary:Juegos → /storage/emulated/0/Juegos ; tree/1234-ABCD:Juegos → /storage/1234-ABCD/Juegos
    private static File treePath(Uri tree) {
        try {
            String id = android.provider.DocumentsContract.getTreeDocumentId(tree);
            int c = id.indexOf(':');
            String vol = c < 0 ? id : id.substring(0, c), rel = c < 0 ? "" : id.substring(c + 1);
            File base = vol.equalsIgnoreCase("primary") ? android.os.Environment.getExternalStorageDirectory() : new File("/storage/" + vol);
            return rel.isEmpty() ? base : new File(base, rel);
        } catch (Exception e) { return null; }
    }

    private boolean hasSources() {
        for (String k : new String[]{SetupService.BASE, SetupService.UPDATE, SetupService.DLC}) if (sp.getString(k, null) != null) return true;
        return false;
    }

    private void confirmDeleteSources() { confirmDeleteSources(this, () -> { nspBytes = -1; rows.setTag(null); refreshRows(); }); }

    // También lo usa el launcher | also used by the launcher
    static void confirmDeleteSources(Activity a, Runnable done) {
        new android.app.AlertDialog.Builder(a)
            .setTitle(t("¿Borrar los .nsp?", "Delete the .nsp files?"))
            .setMessage(t("Se borran del teléfono el juego base, la actualización y el DLC (.nsp) que elegiste. El juego ya está extraído y no los necesita, "
                          + "tampoco para actualizar la app. Tu prod.keys no se toca. Guarda una copia en tu PC si quieres poder reinstalar sin volver a sacarlos de la Switch.",
                          "The base game, update and DLC (.nsp) you picked are deleted from the phone. The game is already extracted and does not need them, "
                          + "not even to update the app. Your prod.keys is not touched. Keep a copy on your PC if you want to reinstall without dumping them again."))
            .setNegativeButton(t("Cancelar", "Cancel"), null)
            .setPositiveButton(t("Borrar", "Delete"), (d, w) -> new Thread(() -> {
                java.util.List<String> failed = GameSetup.deleteSources(a);
                a.runOnUiThread(() -> {
                    android.widget.Toast.makeText(a, failed.isEmpty() ? t("Archivos .nsp borrados.", ".nsp files deleted.")
                        : t("No se pudieron borrar: ", "Could not delete: ") + String.join(", ", failed) + t(". Bórralos desde tu gestor de archivos.", ". Delete them from your file manager."),
                        android.widget.Toast.LENGTH_LONG).show();
                    if (done != null) done.run();
                });
            }, "vxi-delete-nsp").start())
            .show();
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
        int have = 0;
        StringBuilder sig = new StringBuilder();
        for (String r : ROLES) { String u = sp.getString(r, null); if (u != null) have++; sig.append(u).append(sp.getString(r + "_name", "")).append(';'); }
        boolean busy = probing || SetupService.running;
        sig.append(busy);
        boolean again = SetupService.extracted(this);
        go.setEnabled(!busy && (again || have == ROLES.length));
        go.setAlpha(go.isEnabled() ? 1f : 0.5f);
        // No rehacer las filas si no ha cambiado nada (perdería el foco del mando) | don't rebuild unchanged rows (the controller would lose focus)
        if (sig.toString().equals(rows.getTag())) return;
        rows.setTag(sig.toString());
        rows.removeAllViews();
        boolean keys = sp.getString(SetupService.KEYS, null) != null;
        for (int i = 0; i < ROLES.length; i++) {
            String r = ROLES[i], u = sp.getString(r, null), n = sp.getString(r + "_name", null);
            boolean ok = u != null, open = i == 0 || keys;
            LinearLayout row = new LinearLayout(this); row.setOrientation(LinearLayout.HORIZONTAL); row.setGravity(android.view.Gravity.CENTER_VERTICAL);
            TextView tx = label(t("Paso ", "Step ") + (i + 1) + "/5 · " + roleName(r) + "\n" + (ok ? "✔  " + (n == null ? "" : n)
                : open ? t("✘  sin elegir", "✘  not picked") : t("primero elige tu prod.keys", "pick your prod.keys first")), 16, ok ? OK : open ? TEXT : DIM, false);
            row.addView(tx, new LinearLayout.LayoutParams(0, -2, 1));
            Button b = button(ok ? t("Cambiar…", "Change…") : t("Elegir…", "Pick…"), !ok && open);
            b.setEnabled(open && !busy); b.setAlpha(b.isEnabled() ? 1f : 0.5f);
            final int idx = i;
            b.setOnClickListener(v -> startActivityForResult(new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*").addFlags(PICK_FLAGS), PICK_ROLE + idx));
            row.addView(b);
            rows.addView(row, gap(dp(8)));
        }
    }

    @Override protected void onActivityResult(int req, int res, Intent data) {
        super.onActivityResult(req, res, data);
        if (req == PICK_DIR && res == RESULT_OK && data != null && data.getData() != null) {
            File dir = treePath(data.getData());
            File root = dir == null ? null : new File(dir, "VorteX Inferno");
            if (root == null || !(root.isDirectory() || root.mkdirs()) || !root.canWrite()) {
                status.setTextColor(BAD); status.setText(t("No puedo escribir en esa carpeta. Elige otra.", "Cannot write to that folder. Pick another one."));
            } else { sp.edit().putString(GameSetup.ROOT, root.getAbsolutePath()).apply(); status.setText(""); }
            showWhere();
            return;
        }
        if (req >= PICK_ROLE && req < PICK_ROLE + ROLES.length && res == RESULT_OK && data != null && data.getData() != null) {
            Uri u = data.getData(); String role = ROLES[req - PICK_ROLE];
            keep(u);
            probing = true; refreshRows();
            status.setTextColor(DIM); status.setText(t("Comprobando el archivo…", "Checking the file…"));
            new Thread(() -> checkOne(role, u), "vxi-probe").start();
            return;
        }
        if (req != PICK || res != RESULT_OK || data == null) return;
        List<Uri> uris = new ArrayList<>();
        if (data.getClipData() != null) for (int i = 0; i < data.getClipData().getItemCount(); i++) uris.add(data.getClipData().getItemAt(i).getUri());
        else if (data.getData() != null) uris.add(data.getData());
        for (Uri u : uris) {
            keep(u);
        }
        probing = true; refreshRows();
        status.setTextColor(DIM); status.setText(t("Reconociendo tus archivos…", "Recognising your files…"));
        new Thread(() -> classify(uris), "vxi-probe").start();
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
            rows.setTag(null); refreshRows();
        });
    }

    // Un archivo para un paso concreto: tiene que ser lo que pide ese paso | one file for a given step: it must be what the step asks for
    private void checkOne(String role, Uri u) {
        String name = nameOf(u), note = null;
        if (role.equals(SetupService.KEYS)) {
            if ("keys".equals(probe(u, null))) sp.edit().putString(role, u.toString()).putString(role + "_name", name).apply();
            else note = name + ": " + t("no es un archivo de claves (prod.keys).", "not a keys file (prod.keys).");
        } else {
            byte[] keys = null;
            try { keys = SetupService.readKeys(this, Uri.parse(sp.getString(SetupService.KEYS, ""))); } catch (Exception e) { note = t("No puedo leer tu prod.keys: elígelo otra vez.", "Cannot read your prod.keys: pick it again."); }
            if (keys != null) {
                String r = probe(u, keys);
                java.util.Arrays.fill(keys, (byte) 0);
                String want = role.equals(SetupService.BASE) ? "base\t" : role.equals(SetupService.UPDATE) ? "update\t" : "addon\t";
                if (r != null && r.startsWith(want)) sp.edit().putString(role, u.toString()).putString(role + "_name", name).apply();
                else if (r != null && r.startsWith("PB-")) note = name + ": " + SetupService.explain(r);
                else {
                    String is = r == null ? null : r.startsWith("base\t") ? t("el juego base", "the base game") : r.startsWith("update\t") ? t("una actualización", "an update")
                        : r.startsWith("addon\t") ? t("el DLC", "the DLC") : r.equals("keys") ? t("un archivo de claves", "a keys file") : null;
                    note = name + ": " + (is == null ? t("no es un archivo de Diablo II: Resurrected.", "not a Diablo II: Resurrected file.")
                                                     : t("es ", "it is ") + is + t(", no ", ", not ") + roleName(role).toLowerCase(java.util.Locale.ROOT) + ".");
                }
            }
        }
        String n = note;
        ui.post(() -> { probing = false; status.setTextColor(n == null ? OK : BAD); status.setText(n == null ? "✔ " + name : n); rows.setTag(null); refreshRows(); });
    }

    // Lectura y, si se puede, escritura (para poder borrar los .nsp al acabar si el jugador lo pide) | read and, if possible, write (to delete the .nsp files later)
    private static final int PICK_FLAGS = Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION;
    private void keep(Uri u) {
        try { getContentResolver().takePersistableUriPermission(u, Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION); }
        catch (SecurityException e) { try { getContentResolver().takePersistableUriPermission(u, Intent.FLAG_GRANT_READ_URI_PERMISSION); } catch (SecurityException ignored) { } }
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
        screensOff.setVisibility(active ? View.VISIBLE : View.GONE);
        play.setVisibility(ph == SetupService.Phase.DONE ? View.VISIBLE : View.GONE);
        boolean offer = ph == SetupService.Phase.DONE && hasSources();
        if (offer && nspBytes < 0) { nspBytes = 0; new Thread(() -> { long b = GameSetup.sourcesSize(this); ui.post(() -> nspBytes = b); }).start(); }
        freeNsp.setText(t("Borrar los .nsp usados", "Delete the .nsp files used") + (nspBytes > 0 ? t(" (libera ", " (frees ") + GameSetup.gb(nspBytes) + ")" : ""));
        freeNsp.setVisibility(offer ? View.VISIBLE : View.GONE);
        pick.setEnabled(!active);
        for (int i = 0; i < where.getChildCount(); i++) where.getChildAt(i).setEnabled(!active);
        go.setVisibility(ph == SetupService.Phase.DONE ? View.GONE : View.VISIBLE);
        go.setText(ph == SetupService.Phase.FAILED || ph == SetupService.Phase.CANCELLED ? t("Reintentar (sigue donde se quedó)", "Retry (continues where it stopped)") : go.getText());
        refreshRows();
    }
}
