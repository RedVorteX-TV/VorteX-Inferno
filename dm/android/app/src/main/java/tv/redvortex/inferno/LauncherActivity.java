// SPDX-License-Identifier: MIT
// Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
package tv.redvortex.inferno;

// Launcher de VorteX Inferno en Android: idioma del juego, multijugador (crear / unirse) y Jugar. Equivale al launcher de Linux
// (dm/linux/launcher_linux.c) y le pasa lo elegido a DmActivity, que lo pone en el entorno antes de cargar el juego.
// No usa arte ni textos del juego: solo vistas de Android. Se maneja con la pantalla táctil o con el mando (cruceta + A).
// VorteX Inferno launcher on Android: game language, multiplayer (host / join) and Play. The counterpart of the Linux launcher; it hands
// the choices to DmActivity, which sets them in the environment before loading the game. It uses no game art or text, only Android views.

import android.app.Activity;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.net.wifi.WifiManager;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.text.InputType;
import android.view.Gravity;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.app.AlertDialog;
import android.content.ClipData;
import android.content.ClipboardManager;
import android.text.Editable;
import android.text.InputFilter;
import android.text.SpannableString;
import android.text.TextWatcher;
import android.text.style.ForegroundColorSpan;
import android.view.KeyEvent;
import android.widget.AdapterView;
import android.widget.ArrayAdapter;
import android.widget.CheckBox;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.RadioButton;
import android.widget.RadioGroup;
import android.widget.ScrollView;
import android.widget.Spinner;
import android.widget.TextView;

import java.io.File;
import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.Inet4Address;
import java.net.InetAddress;
import java.net.InetSocketAddress;
import java.net.NetworkInterface;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.Collections;
import java.util.LinkedHashMap;
import java.util.List;
import java.text.Normalizer;
import java.util.Locale;
import java.util.Map;

public class LauncherActivity extends Activity {
    static final String EXTRA_NET_HOST = "dmNetHost", EXTRA_NET_JOIN = "dmNetJoin", EXTRA_GAME_LANG = "dmGameLang", EXTRA_PAD_GLYPH = "dmPadGlyph", EXTRA_ENV = "dmEnv", EXTRA_DEADZONE = "dmDeadzone";
    static final int GAME_PORT = 4000, ANNOUNCE_PORT = 4001;
    // Una partida sale de la lista si no se oye su anuncio (1 por segundo) en 10 s: con 4 s parpadeaba al perderse unos pocos por la wifi.
    // Mismo valor que el launcher de Linux | A game leaves the list after 10 s without its announcement (one a second); same as the Linux launcher
    static final long LIST_TTL_MS = 10000;
    static final String YOUTUBE = "https://youtube.com/@redvortex-tv";

    // Idioma del juego: mismos valores que el launcher de Linux (índice de idioma del juego; "" = el que tenga guardado el juego)
    // Game language: the same values as the Linux launcher (the game's language index; "" = whatever the game has saved)
    private static final String[] LANG_VAL = {"", "2", "10", "0", "12", "7", "5", "8"};
    private static final String[] LANG_ES = {"Como en el juego", "Español (España)", "Español (Latam)", "English", "Português (Brasil)", "Русский", "한국어", "中文"};
    private static final String[] LANG_EN = {"Same as in-game", "Spanish (Spain)", "Spanish (Latam)", "English", "Portuguese (Brazil)", "Русский", "한국어", "中文"};

    private static final int RED = 0xffc0392b, BG = 0xff120d0b, PANEL = 0xff1e1714, TEXT = 0xffeadfd6, DIM = 0xff9c8f86;

    private SharedPreferences prefs;
    private Spinner langSpinner;
    // Opciones del juego, las mismas que el launcher de Linux (launcher_linux.c k_opt) y con las mismas variables de entorno.
    // «" "» en val = no se fija (el juego decide). | Game options, the same as the Linux launcher, with the same environment variables.
    private static final class Opt {
        final String key, env, es, en, helpEs, helpEn; final String[] itEs, itEn, val; final int def;
        Opt(String key, String env, String es, String en, String helpEs, String helpEn, String[] itEs, String[] itEn, String[] val, int def) {
            this.key = key; this.env = env; this.es = es; this.en = en; this.helpEs = helpEs; this.helpEn = helpEn; this.itEs = itEs; this.itEn = itEn; this.val = val; this.def = def;
        }
    }
    private static final Opt[] OPTS = {
        new Opt("res", "DM_GAME_RES", "Resolución", "Resolution",
            "Resolución de salida. Automática la elige según tu pantalla; 720p es la de Switch en portátil (menos consumo); 1080p, la más nítida.",
            "Output resolution. Automatic picks it from your screen; 720p matches the Switch in handheld mode (less power); 1080p is the sharpest.",
            new String[]{"Automática", "720p (Switch portátil)", "900p", "1080p"}, new String[]{"Automatic", "720p (Switch handheld)", "900p", "1080p"}, new String[]{"", "720", "900", "1080"}, 0),
        new Opt("scale3d", "DM_3D_SCALE", "Calidad 3D", "3D quality",
            "Escala del mundo 3D respecto a la salida. Automática baja sola si caen los FPS; 100 % es la más nítida.",
            "Scale of the 3D world relative to the output. Automatic lowers itself when FPS drop; 100% is the sharpest.",
            new String[]{"Automática", "70 %", "85 %", "100 %"}, new String[]{"Automatic", "70%", "85%", "100%"}, new String[]{"", "0.70", "0.85", "1.0"}, 0),
        new Opt("fps", "DM_PRESENT_HZ", "Límite de FPS", "FPS limit",
            "30 FPS ahorra batería y temperatura y da una imagen más estable.", "30 FPS saves battery and heat and gives a steadier picture.",
            new String[]{"60", "30"}, new String[]{"60", "30"}, new String[]{"", "30"}, 0),
        new Opt("fpscounter", "DM_FPS_COUNTER", "Contador de FPS", "FPS counter",
            "Muestra los FPS reales en la esquina superior izquierda de la imagen.", "Shows the real FPS in the top-left corner of the picture.",
            new String[]{"No", "Sí"}, new String[]{"No", "Yes"}, new String[]{"0", "1"}, 0),
        new Opt("deadzone", null, "Zona muerta de los sticks", "Stick deadzone",
            "Súbela si el personaje se mueve solo; bájala si al stick le cuesta reaccionar.", "Raise it if the character moves on its own; lower it if the stick feels slow to react.",
            new String[]{"5 %", "10 %", "15 %", "20 %", "25 %"}, new String[]{"5%", "10%", "15%", "20%", "25%"}, new String[]{"5", "10", "15", "20", "25"}, 2),
        new Opt("rumble", "DM_RUMBLE", "Vibración del mando", "Controller rumble",
            "La vibración del propio juego (hechizos, golpes, daño recibido), como en consola. Vibra el mando si tiene motores; si no, la consola o el móvil.",
            "The game's own rumble (spells, hits, damage taken), as on console. The controller vibrates if it has motors; otherwise the console or phone.",
            new String[]{"Sí", "No"}, new String[]{"Yes", "No"}, new String[]{"1", "0"}, 0),
        new Opt("glyph", null, "Iconos de botones", "Button icons",
            "Iconos y posición de A/B/X/Y. Automático: Xbox, salvo mandos de Sony o Nintendo. Con Xbox, abajo confirma y derecha vuelve atrás.",
            "Icons and positions of A/B/X/Y. Automatic: Xbox, except Sony or Nintendo pads. With Xbox, bottom confirms and right goes back.",
            new String[]{"Automático", "Xbox", "PlayStation", "Nintendo Switch"}, new String[]{"Automatic", "Xbox", "PlayStation", "Nintendo Switch"}, new String[]{"", "xbox", "ps", "switch"}, 0),
        new Opt("voice", "DM_VOICE", "Voces", "Voices",
            "Idioma de las voces. Como el texto: en español si el juego está en español y tus archivos traen esas voces.",
            "Voice language. Same as text: Spanish voices when the game text is Spanish and your files include them.",
            new String[]{"Como el texto", "Español", "English"}, new String[]{"Same as text", "Spanish", "English"}, new String[]{"auto", "es", "en"}, 0),
    };
    private final Spinner[] optSpin = new Spinner[OPTS.length];
    private RadioGroup netGroup;
    private LinearLayout hostPanel, joinPanel, gamesList;
    private TextView gamesEmpty, hostInfo;
    private EditText addrEdit;
    // Pestañas «Juego» / «Multijugador», como el launcher de Linux: R1 / L1, Tab o tocándolas | tabs, as on Linux: R1 / L1, Tab or touch
    private int tab;
    private final Button[] tabBtn = new Button[2];
    private final LinearLayout[] tabBody = new LinearLayout[2];
    private TextView tabHint;
    // Crear partida: nombre, nivel mínimo, máximo, contraseña y abrir a Internet | host options
    private static final int[] LEVELS = {0, 2, 5, 10, 15, 20, 25, 30, 35, 40, 45, 50, 55, 60, 65, 70, 75, 80, 85, 90, 95, 99};
    private EditText nameEdit, passEdit, searchEdit, codeEdit;
    private Spinner lvlSpin, maxSpin, diffSpin;
    // Driver gráfico (Vulkan) | graphics driver
    private static final int REQ_DRIVER = 41;
    private Spinner drvSpin; private Button drvDel; private TextView drvInfo; private LinearLayout drvPanel;
    private List<VkDrivers.Driver> drvList = new ArrayList<>();
    private CheckBox keepPass, publicBox;
    private TextView publicInfo;
    private Button copyCode;
    private volatile NetTools.Open opened;    // lo abierto en el router (null = nada) | what is open on the router
    private volatile boolean opening;
    private boolean playedPublic;

    // Partidas anunciadas en la red local (VXIN|proto|puerto|en_partida|elysium|lleno|personaje|plataforma|versión), por ip:puerto
    // Games announced on the local network, keyed by ip:port
    private static final class Game { String ip, name, platform, version = "", gname = ""; int port, proto, diff = -1, minlvl, players, max; boolean inGame, elysium, full, lock; long seen;
        // misma versión de VorteX Inferno y mismo protocolo: si no, el anfitrión la rechazaría | same VorteX Inferno version and protocol, or the host refuses
        boolean compatible() { return proto == BuildConfig.DM_NET_PROTO && version.equals(BuildConfig.DM_VORTEX_VERSION); } }
    private final Map<String, Game> games = Collections.synchronizedMap(new LinkedHashMap<>());
    private volatile boolean listening;
    private DatagramSocket socket;
    private WifiManager.MulticastLock multicastLock;
    private final Handler ui = new Handler(Looper.getMainLooper());
    private final Runnable refresh = new Runnable() { @Override public void run() { showGames(); ui.postDelayed(this, 1000); } };

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        // El juego ya está corriendo en este proceso (se volvió a pulsar el icono): directo a él, no se puede arrancar dos veces
        // The game is already running in this process (the icon was tapped again): go straight to it, it cannot start twice
        if (DmActivity.running) { startActivity(new Intent(this, DmActivity.class)); finish(); return; }
        Lang.init(this);
        prefs = getSharedPreferences("launcher", MODE_PRIVATE);
        setContentView(build());
        immersive();
        checkDriverProbe();
        // Driver PanVK integrado (GPU Mali): se copia del APK en segundo plano y se rellena el selector al terminar
        // Bundled PanVK driver (Mali GPUs): copied out of the APK in the background; the picker is refilled when done
        if (VkDrivers.mali()) new Thread(() -> { if (VkDrivers.ensureBuiltin(this)) ui.post(() -> { if (!isFinishing() && drvSpin != null) fillDrivers(driverPref()); }); }, "vxi-panvk").start();
    }

    // Driver elegido: lo guardado; sin nada guardado, el integrado en las Mali (si ya está copiado) y si no el del sistema
    // Chosen driver: the saved one; with nothing saved, the bundled one on Mali (once copied), otherwise the system's
    private String driverPref() {
        if (prefs.contains("vk_driver")) return prefs.getString("vk_driver", "");
        return VkDrivers.mali() && VkDrivers.find(this, VkDrivers.BUILTIN) != null ? VkDrivers.BUILTIN : "";
    }

    // Red de seguridad del driver integrado: play() marca drv_pending y DmActivity lo quita cuando el juego lleva un rato en marcha o se cierra
    // bien. Si al volver al launcher sigue marcado, el juego se cerró al arrancar; a la segunda seguida se vuelve al driver del sistema.
    // Safety net for the bundled driver: play() sets drv_pending and DmActivity clears it once the game has run for a while or closes cleanly.
    // Still set when the launcher comes back = the game died while starting; after two in a row, back to the system driver.
    private void checkDriverProbe() {
        if (!prefs.getBoolean("drv_pending", false)) return;
        int fails = prefs.getInt("drv_fails", 0) + 1;
        SharedPreferences.Editor ed = prefs.edit().remove("drv_pending");
        if (fails < 2) { ed.putInt("drv_fails", fails).commit(); return; }
        ed.putInt("drv_fails", 0).putString("vk_driver", "").commit();
        if (drvSpin != null) fillDrivers("");
        new android.app.AlertDialog.Builder(this).setTitle(t("Driver gráfico", "Graphics driver"))
                .setMessage(t("Con el driver PanVK integrado el juego se ha cerrado al arrancar dos veces seguidas, así que he vuelto al driver del sistema. Puedes volver a elegirlo en «Driver gráfico (Vulkan)».",
                              "With the bundled PanVK driver the game closed while starting twice in a row, so the system driver is back. You can pick it again under \"Graphics driver (Vulkan)\"."))
                .setPositiveButton("OK", null).show();
    }

    private String t(String spanish, String english) { return Lang.t(spanish, english); }
    private String[] t(String[] spanish, String[] english) { String[] r = new String[english.length]; for (int i = 0; i < r.length; i++) r[i] = Lang.t(spanish[i], english[i]); return r; }

    private void immersive() {
        WindowInsetsController c = getWindow().getInsetsController();
        if (c != null) { c.hide(WindowInsets.Type.systemBars()); c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE); }
    }

    private int dp(int v) { return Math.round(v * getResources().getDisplayMetrics().density); }

    private TextView label(String s, int sp, int color, boolean bold) {
        TextView v = new TextView(this); v.setText(s); v.setTextSize(sp); v.setTextColor(color);
        if (bold) v.setTypeface(Typeface.DEFAULT_BOLD);
        return v;
    }

    private Button button(String s, boolean primary) {
        Button v = new Button(this); v.setText(s); v.setTextSize(18); v.setAllCaps(false); v.setTextColor(Color.WHITE);
        GradientDrawable g = new GradientDrawable(); g.setCornerRadius(dp(10)); g.setColor(primary ? RED : 0xff3a2c26); g.setStroke(dp(2), 0x00000000);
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

    private static LinearLayout.LayoutParams gap(int top) {
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(-1, -2); lp.topMargin = top; return lp;
    }

    private Spinner spinner(String[] items, int sp) {
        Spinner s = new Spinner(this);
        ArrayAdapter<String> a = new ArrayAdapter<String>(this, android.R.layout.simple_spinner_item, items) {
            @Override public View getView(int pos, View cv, android.view.ViewGroup parent) { TextView v = (TextView) super.getView(pos, cv, parent); v.setTextColor(TEXT); v.setTextSize(sp); return v; }
        };
        a.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        s.setAdapter(a);
        return s;
    }

    private EditText edit(String text, String hint, boolean password) {
        EditText e = new EditText(this); e.setTextColor(TEXT); e.setHintTextColor(DIM); e.setTextSize(18); e.setSingleLine(true);
        if (password) e.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD);
        if (hint != null) e.setHint(hint);
        e.setText(text);
        return e;
    }

    private CheckBox check(String text, boolean on) {
        CheckBox c = new CheckBox(this); c.setText(text); c.setTextColor(TEXT); c.setTextSize(17); c.setChecked(on);
        c.setButtonTintList(android.content.res.ColorStateList.valueOf(RED));
        return c;
    }

    // Lo mismo que dm_net_clean_name (dm_netproto.h): sin «|» ni caracteres de control (van dentro del anuncio) | no '|' nor controls
    static final int NAME_MAX = 24, PASS_MAX = 32, MAX_PLAYERS = 8, DEFAULT_PLAYERS = 4;
    private static final InputFilter CLEAN = (src, start, end, dst, ds, de) -> {
        StringBuilder b = null;
        for (int k = start; k < end; k++) { char c = src.charAt(k); if (c == '|' || c < 0x20 || c == 0x7f) { if (b == null) b = new StringBuilder(src.subSequence(start, k)); } else if (b != null) b.append(c); }
        return b == null ? null : b.toString();
    };
    static String cleanName(String s) {
        StringBuilder b = new StringBuilder(); int n = 0;
        for (int k = 0; k < s.length() && n < NAME_MAX; ) { int cp = s.codePointAt(k); k += Character.charCount(cp);
            if (cp == '|' || cp < 0x20 || cp == 0x7f) continue; b.appendCodePoint(cp); n++; }
        return b.toString().trim();
    }

    // ---- Pestañas | tabs ----
    private void setTab(int k) {
        tab = k;
        for (int i = 0; i < 2; i++) {
            tabBody[i].setVisibility(i == k ? View.VISIBLE : View.GONE);
            GradientDrawable g = (GradientDrawable) tabBtn[i].getBackground(); g.setColor(i == k ? RED : 0xff3a2c26);
            tabBtn[i].setTextColor(i == k ? Color.WHITE : 0xffb8aaa0);
        }
        updateTabLabels(); updateTabHint();
    }
    // Con el multijugador activo, la pestaña lleva un punto dorado (como en Linux) | gold dot on the tab while multiplayer is on
    private void updateTabLabels() {
        if (tabBtn[1] == null || netGroup == null) return;
        String base = t("Multijugador", "Multiplayer");
        if (netGroup.getCheckedRadioButtonId() - 100 > 0) {
            SpannableString sp = new SpannableString(base + "  ●"); sp.setSpan(new ForegroundColorSpan(0xffffd27f), base.length() + 2, base.length() + 3, 0);
            tabBtn[1].setText(sp);
        } else tabBtn[1].setText(base);
    }
    // R1 / L1 según los iconos elegidos (RB / LB con Xbox, R / L con Switch) | button names follow the chosen icons
    private void updateTabHint() {
        if (tabHint == null) return;
        String g = "";
        for (int k = 0; k < OPTS.length; k++) if (OPTS[k].key.equals("glyph") && optSpin[k] != null) g = OPTS[k].val[optSpin[k].getSelectedItemPosition()];
        String keys = g.equals("xbox") ? "RB / LB" : g.equals("switch") ? "R / L" : g.equals("ps") ? "R1 / L1" : "R1 / L1 (RB / LB)";
        tabHint.setText(Lang.tf("Cambia de pestaña con %s (Tab en el teclado) o tocándola.", "Switch tabs with %s (Tab on a keyboard) or by tapping them.", keys));
    }
    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        int k = e.getKeyCode();
        if (tabBtn[0] != null && (k == KeyEvent.KEYCODE_BUTTON_R1 || k == KeyEvent.KEYCODE_BUTTON_L1 || k == KeyEvent.KEYCODE_TAB)) {
            if (e.getAction() == KeyEvent.ACTION_DOWN && e.getRepeatCount() == 0) { setTab(tab == 0 ? 1 : 0); tabBtn[tab].requestFocus(); }
            return true;
        }
        return super.dispatchKeyEvent(e);
    }

    private View build() {
        ScrollView scroll = new ScrollView(this); scroll.setBackgroundColor(BG); scroll.setFillViewport(true);
        LinearLayout root = new LinearLayout(this); root.setOrientation(LinearLayout.VERTICAL); root.setPadding(dp(32), dp(20), dp(32), dp(20));
        scroll.addView(root);

        TextView title = label("VorteX Inferno", 30, TEXT, true); root.addView(title);
        root.addView(label(t("Port no oficial basado en el de jhaizhou-ops (MIT). Usa tus propios archivos del juego.",
                             "Unofficial port based on jhaizhou-ops' work (MIT). Uses your own game files."), 14, DIM, false));

        // Aviso de versión nueva en las releases de GitHub (UpdateCheck) | new version notice from the GitHub releases
        updatePanel = panel(); updatePanel.setVisibility(View.GONE); root.addView(updatePanel, gap(dp(12)));
        UpdateCheck.Found known = UpdateCheck.cached(this);
        if (known != null) showUpdate(known);
        UpdateCheck.check(this, f -> ui.post(() -> showUpdate(f)));

        // ¿Está preparado el juego? Si no, primero «Preparar el juego» (SetupActivity: tus .nsp + prod.keys → el juego en el teléfono)
        // Is the game prepared? If not, "Prepare the game" first (SetupActivity: your .nsp + prod.keys → the game on the phone)
        boolean ready = GameSetup.ready(this) || GameSetup.packReady(this);
        if (!ready || SetupService.running) {
            LinearLayout sp = panel(); root.addView(sp, gap(dp(16)));
            boolean again = SetupService.extracted(this);
            sp.addView(label(SetupService.running ? t("Preparando el juego…", "Preparing the game…")
                : again ? t("Esta versión necesita rehacer el paquete del juego", "This version needs to rebuild the game pack")
                : t("El juego aún no está preparado", "The game is not prepared yet"), 18, TEXT, true));
            sp.addView(label(again ? t("Tus archivos ya están extraídos: solo tarda unos minutos.", "Your files are already extracted: it only takes a few minutes.")
                : t("Necesitas tus archivos de la Switch: juego base, actualización 1.0.35.0 y DLC Reign of the Warlock (.nsp) y tu prod.keys. La app extrae y prepara el juego ella sola.",
                    "You need your Switch files: base game, 1.0.35.0 update and Reign of the Warlock DLC (.nsp) and your prod.keys. The app extracts and prepares the game by itself."), 14, DIM, false));
            Button prep = button(SetupService.running ? t("Ver el progreso", "See the progress") : t("Preparar el juego", "Prepare the game"), true); prep.setTextSize(20);
            prep.setOnClickListener(v -> { startActivity(new Intent(this, SetupActivity.class)); finish(); });
            sp.addView(prep, gap(dp(10)));
            if (!SetupService.running) {
                TextView adv = label(t("Avanzado: ya copié el paquete hecho en el PC a Download/VorteX Inferno → Jugar igualmente",
                                       "Advanced: I already copied a PC-made pack to Download/VorteX Inferno → play anyway"), 13, DIM, false);
                adv.setFocusable(true); adv.setPadding(0, dp(10), 0, 0);
                adv.setOnClickListener(v -> play(null, null, null));
                sp.addView(adv);
            }
            prep.requestFocus();
        }

        // Pestañas: «Juego» (idioma y opciones) y «Multijugador», como en Linux | tabs: "Game" (language, options) and "Multiplayer", as on Linux
        LinearLayout bar = new LinearLayout(this); bar.setOrientation(LinearLayout.HORIZONTAL); root.addView(bar, gap(dp(16)));
        for (int k = 0; k < 2; k++) {
            final int kk = k;
            tabBtn[k] = button(k == 0 ? t("Juego", "Game") : t("Multijugador", "Multiplayer"), false); tabBtn[k].setTextSize(19);
            tabBtn[k].setOnClickListener(v -> setTab(kk));
            LinearLayout.LayoutParams tl = new LinearLayout.LayoutParams(0, -2, 1); if (k == 1) tl.leftMargin = dp(8);
            bar.addView(tabBtn[k], tl);
            tabBody[k] = new LinearLayout(this); tabBody[k].setOrientation(LinearLayout.VERTICAL);
        }
        tabHint = label("", 12, DIM, false); tabHint.setGravity(Gravity.CENTER_HORIZONTAL); root.addView(tabHint, gap(dp(4)));
        root.addView(tabBody[0]); root.addView(tabBody[1]);
        LinearLayout gameTab = tabBody[0], netTab = tabBody[1];

        // Idioma del juego | Game language
        LinearLayout lp = panel(); gameTab.addView(lp, gap(dp(12)));
        lp.addView(label(t("Idioma del juego", "Game language"), 18, TEXT, true));
        langSpinner = spinner(t(LANG_ES, LANG_EN), 18);
        langSpinner.setSelection(Math.max(0, Math.min(LANG_VAL.length - 1, prefs.getInt("lang", 0))));
        lp.addView(langSpinner);
        lp.addView(label(t("Texto y voces a la vez. Las voces van en ese idioma si tus archivos las traen; si no, en inglés.",
                           "Text and voices together. Voices use that language when your files include it, otherwise English."), 13, DIM, false));

        // Opciones (como en Linux) | options (as on Linux)
        LinearLayout op = panel(); gameTab.addView(op, gap(dp(12)));
        op.addView(label(t("Opciones", "Options"), 18, TEXT, true));
        for (int k = 0; k < OPTS.length; k++) {
            Opt o = OPTS[k];
            op.addView(label(t(o.es, o.en), 16, TEXT, false), gap(dp(10)));
            Spinner sp = spinner(t(o.itEs, o.itEn), 17);
            sp.setSelection(Math.max(0, Math.min(o.val.length - 1, prefs.getInt("opt_" + o.key, o.def))));
            op.addView(sp);
            op.addView(label(t(o.helpEs, o.helpEn), 12, DIM, false));
            optSpin[k] = sp;
            if (o.key.equals("glyph")) sp.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
                @Override public void onItemSelected(AdapterView<?> pa, View v, int pos, long id) { updateTabHint(); }
                @Override public void onNothingSelected(AdapterView<?> pa) { } });
        }

        // Driver gráfico (Vulkan), con GPU Adreno o Mali | graphics driver, Adreno or Mali GPUs
        if (VkDrivers.supported()) {
            drvPanel = panel(); gameTab.addView(drvPanel, gap(dp(12)));
            drvPanel.addView(label(t("Driver gráfico (Vulkan)", "Graphics driver (Vulkan)"), 18, TEXT, true));
            drvSpin = spinner(new String[]{""}, 17); drvPanel.addView(drvSpin);
            drvInfo = label("", 12, DIM, false); drvPanel.addView(drvInfo);
            drvSpin.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
                @Override public void onItemSelected(AdapterView<?> pa, View v, int pos, long id) { updateDriverInfo(); }
                @Override public void onNothingSelected(AdapterView<?> pa) { } });
            LinearLayout dr = new LinearLayout(this); dr.setOrientation(LinearLayout.HORIZONTAL);
            Button add = button(t("Añadir driver (.zip)", "Add driver (.zip)"), false);
            add.setOnClickListener(v -> {
                Intent pick = new Intent(Intent.ACTION_OPEN_DOCUMENT).addCategory(Intent.CATEGORY_OPENABLE).setType("*/*")
                        .putExtra(Intent.EXTRA_MIME_TYPES, new String[]{"application/zip", "application/x-zip-compressed", "application/octet-stream"});
                try { startActivityForResult(pick, REQ_DRIVER); }
                catch (android.content.ActivityNotFoundException e) { android.widget.Toast.makeText(this, t("No hay selector de archivos.", "No file picker available."), android.widget.Toast.LENGTH_LONG).show(); }
            });
            dr.addView(add, new LinearLayout.LayoutParams(0, -2, 1));
            drvDel = button(t("Quitar", "Remove"), false);
            drvDel.setOnClickListener(v -> {
                VkDrivers.Driver d = selectedDriver(); if (d == null) return;
                new android.app.AlertDialog.Builder(this).setTitle(d.title())
                        .setMessage(t("¿Quitar este driver?", "Remove this driver?"))
                        .setPositiveButton(t("Quitar", "Remove"), (dlg, w) -> { VkDrivers.remove(this, d.dir); prefs.edit().putString("vk_driver", "").apply(); fillDrivers(""); })
                        .setNegativeButton(t("Cancelar", "Cancel"), null).show();
            });
            LinearLayout.LayoutParams dl = new LinearLayout.LayoutParams(-2, -2); dl.leftMargin = dp(8);
            dr.addView(drvDel, dl);
            drvPanel.addView(dr, gap(dp(8)));
            drvPanel.addView(label(VkDrivers.mali()
                    ? t("En GPU Mali la app trae Mesa PanVK y lo usa por defecto. Puedes añadir una versión más nueva en formato AdrenoTools (por ejemplo de panvk-kbase-android). Si el juego no arranca o se ve mal, vuelve a «Del sistema».",
                        "On Mali GPUs the app ships Mesa PanVK and uses it by default. You can add a newer version in AdrenoTools format (for example from panvk-kbase-android). If the game does not start or looks wrong, go back to \"System\".")
                    : t("Paquetes de AdrenoTools (por ejemplo Mesa Turnip), los mismos que usan los emuladores. Si el juego no arranca o se ve mal, vuelve a «Del sistema».",
                        "AdrenoTools packages (for example Mesa Turnip), the same ones emulators use. If the game does not start or looks wrong, go back to \"System\"."), 12, DIM, false), gap(dp(6)));
            fillDrivers(driverPref());
        }

        // Multijugador | Multiplayer
        LinearLayout np = panel(); netTab.addView(np, gap(dp(12)));
        np.addView(label(t("Multijugador (experimental)", "Multiplayer (experimental)"), 18, TEXT, true));
        netGroup = new RadioGroup(this); netGroup.setOrientation(RadioGroup.HORIZONTAL);
        String[] opts = {t("Jugar solo", "Play alone"), t("Crear partida", "Host a game"), t("Unirse", "Join a game")};
        for (int i = 0; i < opts.length; i++) {
            RadioButton r = new RadioButton(this); r.setText(opts[i]); r.setTextColor(TEXT); r.setTextSize(18); r.setId(100 + i);
            r.setButtonTintList(android.content.res.ColorStateList.valueOf(RED)); r.setPadding(dp(4), 0, dp(24), 0);
            netGroup.addView(r);
        }
        np.addView(netGroup);

        // Crear partida | host
        hostPanel = new LinearLayout(this); hostPanel.setOrientation(LinearLayout.VERTICAL);
        hostInfo = label("", 14, DIM, false); hostPanel.addView(hostInfo);
        hostPanel.addView(label(t("Nombre de la partida", "Game name"), 16, TEXT, false), gap(dp(10)));
        nameEdit = edit(prefs.getString("net_name", ""), t("Vacío: «Partida de <tu personaje>»", "Empty: \"<your character>'s game\""), false);
        nameEdit.setFilters(new InputFilter[]{ new InputFilter.LengthFilter(4 * NAME_MAX), CLEAN });
        hostPanel.addView(nameEdit);
        hostPanel.addView(label(t("Nivel mínimo del personaje", "Minimum character level"), 16, TEXT, false), gap(dp(10)));
        String[] lv = new String[LEVELS.length]; lv[0] = t("Sin mínimo", "No minimum"); for (int k = 1; k < LEVELS.length; k++) lv[k] = String.valueOf(LEVELS[k]);
        lvlSpin = spinner(lv, 17);
        int keepLvl = prefs.getInt("net_minlvl", 0); for (int k = 0; k < LEVELS.length; k++) if (LEVELS[k] == keepLvl) lvlSpin.setSelection(k);
        hostPanel.addView(lvlSpin);
        hostPanel.addView(label(t("Lo comprueba el anfitrión con el personaje que entra; si no llega, se le dice al invitado.",
                                  "The host checks it with the joining character; if it falls short, the guest is told."), 12, DIM, false));
        hostPanel.addView(label(t("Máximo de jugadores", "Maximum players"), 16, TEXT, false), gap(dp(10)));
        // De 2 a 8 como el juego, 4 por defecto (DM_NET_MAX_PLAYERS / DM_NET_DEFAULT_PLAYERS en dm_netproto.h) | 2 to 8, 4 by default
        String[] mx = new String[MAX_PLAYERS - 1]; for (int k = 0; k < mx.length; k++) mx[k] = String.valueOf(k + 2);
        maxSpin = spinner(mx, 17);
        maxSpin.setSelection(Math.max(2, Math.min(MAX_PLAYERS, prefs.getInt("net_max", DEFAULT_PLAYERS))) - 2);
        hostPanel.addView(maxSpin);
        hostPanel.addView(label(t("Contándote a ti: de 2 a 8 jugadores. Más de 4 puede ir lento si tu equipo no es potente.",
                                  "Including you: 2 to 8 players. More than 4 may run slowly if your device is not powerful."), 12, DIM, false));
        hostPanel.addView(label(t("Contraseña (opcional)", "Password (optional)"), 16, TEXT, false), gap(dp(10)));
        passEdit = edit(prefs.getBoolean("net_keeppass", false) ? prefs.getString("net_pass", "") : "", t("Sin contraseña", "No password"), true);
        passEdit.setFilters(new InputFilter[]{ new InputFilter.LengthFilter(PASS_MAX), CLEAN });
        hostPanel.addView(passEdit);
        keepPass = check(t("Recordar la contraseña", "Remember the password"), prefs.getBoolean("net_keeppass", false)); hostPanel.addView(keepPass);
        hostPanel.addView(label(t("Sin ella no se puede entrar. No viaja por la red: se comprueba con un reto.",
                                  "Nobody gets in without it. It never travels over the network: it is checked with a challenge."), 12, DIM, false));
        if (NetTools.hasOnline()) {
            publicBox = check(t("Abrir a Internet", "Open to the Internet"), prefs.getBoolean("net_public", false)); hostPanel.addView(publicBox, gap(dp(10)));
            hostPanel.addView(label(t("Abre el puerto en tu router y te da un código de partida para pasárselo a tu amigo por privado. El código lleva tu IP pública: no lo publiques.",
                                      "Opens the port on your router and gives you a game code to send to your friend privately. The code carries your public IP: don't post it."), 12, DIM, false));
            publicInfo = label("", 15, TEXT, false); hostPanel.addView(publicInfo, gap(dp(4)));
            copyCode = button(t("Copiar el código", "Copy the code"), false); copyCode.setVisibility(View.GONE);
            copyCode.setOnClickListener(v -> { NetTools.Open o = opened; if (o == null) return; String c = o.ok4 ? o.code4 : o.code6;
                ClipboardManager cm = getSystemService(ClipboardManager.class); if (cm != null) cm.setPrimaryClip(ClipData.newPlainText("VorteX Inferno", c));
                android.widget.Toast.makeText(this, t("Código copiado.", "Code copied."), android.widget.Toast.LENGTH_SHORT).show(); });
            hostPanel.addView(copyCode, gap(dp(6)));
            publicBox.setOnCheckedChangeListener((cb, on) -> updatePublic());
        }
        np.addView(hostPanel);

        // Unirse | join
        joinPanel = new LinearLayout(this); joinPanel.setOrientation(LinearLayout.VERTICAL);
        joinPanel.addView(label(t("Partidas en tu red local (se actualiza sola)", "Games on your local network (updates by itself)"), 15, TEXT, false), gap(dp(8)));
        LinearLayout filt = new LinearLayout(this); filt.setOrientation(LinearLayout.HORIZONTAL); filt.setGravity(Gravity.CENTER_VERTICAL);
        diffSpin = spinner(new String[]{t("Todas las dificultades", "All difficulties"), t("Normal", "Normal"), t("Pesadilla", "Nightmare"), t("Infierno", "Hell")}, 16);
        filt.addView(diffSpin, new LinearLayout.LayoutParams(0, -2, 1));
        searchEdit = edit("", t("Buscar por nombre", "Search by name"), false);
        filt.addView(searchEdit, new LinearLayout.LayoutParams(0, -2, 1));
        joinPanel.addView(filt);
        diffSpin.setOnItemSelectedListener(new AdapterView.OnItemSelectedListener() {
            @Override public void onItemSelected(AdapterView<?> pa, View v, int pos, long id) { gamesList.setTag(null); showGames(); }
            @Override public void onNothingSelected(AdapterView<?> pa) { } });
        searchEdit.addTextChangedListener(new TextWatcher() {
            @Override public void beforeTextChanged(CharSequence c, int a, int b, int d) { }
            @Override public void onTextChanged(CharSequence c, int a, int b, int d) { }
            @Override public void afterTextChanged(Editable e) { gamesList.setTag(null); showGames(); } });
        gamesList = new LinearLayout(this); gamesList.setOrientation(LinearLayout.VERTICAL); joinPanel.addView(gamesList);
        gamesEmpty = label(t("Buscando partidas…", "Looking for games…"), 14, DIM, false); joinPanel.addView(gamesEmpty);
        joinPanel.addView(label(t("Tu versión: ", "Your version: ") + BuildConfig.DM_VORTEX_VERSION, 12, DIM, false));
        joinPanel.addView(label(t("O escribe la dirección (IP:puerto), por ejemplo por Tailscale o ZeroTier:",
                                  "Or type the address (IP:port), for example over Tailscale or ZeroTier:"), 14, DIM, false), gap(dp(10)));
        LinearLayout row = new LinearLayout(this); row.setOrientation(LinearLayout.HORIZONTAL); row.setGravity(Gravity.CENTER_VERTICAL);
        addrEdit = edit(prefs.getString("net_addr", "192.168.1.2:" + GAME_PORT), null, false);
        addrEdit.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI);
        row.addView(addrEdit, new LinearLayout.LayoutParams(0, -2, 1));
        Button joinAddr = button(t("Unirse a esta dirección", "Join this address"), false);
        joinAddr.setOnClickListener(v -> joinManual());
        row.addView(joinAddr);
        joinPanel.addView(row);
        if (NetTools.hasOnline()) {
            joinPanel.addView(label(t("Código de partida (Internet)", "Game code (Internet)"), 16, TEXT, false), gap(dp(12)));
            joinPanel.addView(label(t("El que te pasa el anfitrión (VX-…). También vale IP:puerto, [IPv6]:puerto o un nombre.",
                                      "The one the host sends you (VX-…). IP:port, [IPv6]:port or a host name also work."), 12, DIM, false));
            LinearLayout crow = new LinearLayout(this); crow.setOrientation(LinearLayout.HORIZONTAL); crow.setGravity(Gravity.CENTER_VERTICAL);
            codeEdit = edit(prefs.getString("net_code", ""), "VX-XXXX-XXXX-XXXXX", false);
            codeEdit.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_CAP_CHARACTERS | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS);
            crow.addView(codeEdit, new LinearLayout.LayoutParams(0, -2, 1));
            Button joinCode = button(t("Unirse con el código", "Join with the code"), false);
            joinCode.setOnClickListener(v -> { String c = codeEdit.getText().toString().trim(); if (c.isEmpty()) return;
                prefs.edit().putString("net_code", c).apply(); join(c, false, c); });
            crow.addView(joinCode);
            joinPanel.addView(crow);
        }
        np.addView(joinPanel);

        netGroup.setOnCheckedChangeListener((g, id) -> updateNet());
        netGroup.check(100);   // como en Linux, siempre empieza en «Jugar solo» | as on Linux, always starts at "Play alone"
        setTab(0);

        Button play = button(t("Jugar", "Play"), true); play.setTextSize(22);
        play.setOnClickListener(v -> {
            int mode = netGroup.getCheckedRadioButtonId() - 100;
            if (mode == 1) playHost();
            else if (mode == 2) joinManual();
            else play(null, null, null);
        });
        root.addView(play, gap(dp(18)));
        if (ready && !SetupService.running) play.requestFocus();
        else { play.setEnabled(false); play.setAlpha(0.5f); }
        // Canal de YouTube del autor del port | the port author's YouTube channel
        Button yt = button(t("▶  Canal de YouTube: RedVorteX-TV", "▶  YouTube channel: RedVorteX-TV"), false);
        yt.setOnClickListener(v -> { try { startActivity(new Intent(Intent.ACTION_VIEW, android.net.Uri.parse(YOUTUBE))); } catch (android.content.ActivityNotFoundException ignored) { } });
        root.addView(yt, gap(dp(10)));
        TextView ytAbout = label(t("Vídeos de consolas Android, portátiles (handhelds) y ports de juegos como este.",
                                   "Videos about Android consoles, handhelds and game ports like this one."), 13, DIM, false);
        ytAbout.setGravity(android.view.Gravity.CENTER_HORIZONTAL);
        root.addView(ytAbout, gap(dp(4)));
        // Compartir el registro del juego (esta vez y la anterior, también si se cerró de golpe) sin tener que abrir el juego
        // Share the game log (this run and the previous one, also after a crash) without opening the game
        File ext = getExternalFilesDir(null), internal = new File(getFilesDir(), "dm");
        File runtime = new File(internal, "out/main.patched.bin").canRead() || ext == null ? internal : new File(ext, "dm");
        File bootLog = new File(runtime, "boot.log");
        if (bootLog.length() > 0) {
            Button share = button(t("Compartir diagnóstico (registro del juego)", "Share diagnostics (game log)"), false);
            share.setOnClickListener(v -> DmActivity.shareLogFile(this, bootLog.getAbsolutePath()));
            root.addView(share, gap(dp(10)));
            Button issue = button(t("Informar de un fallo en GitHub", "Report a bug on GitHub"), false);
            issue.setOnClickListener(v -> BugReport.start(this, bootLog));
            root.addView(issue, gap(dp(8)));
            root.addView(label(t("Si el juego se ha cerrado de golpe, hazlo antes de volver a abrirlo: el registro lleva esta partida y la anterior. "
                                 + "GitHub: se guarda el diagnóstico en Descargas/VorteX Inferno/diagnostico y se abre una incidencia ya rellena; adjunta el archivo y envíala con tu cuenta.",
                                 "If the game crashed, do it before opening the game again: the log holds this run and the previous one. "
                                 + "GitHub: the diagnostics are saved to Download/VorteX Inferno/diagnostico and a prefilled issue opens; attach the file and submit it with your account."), 12, DIM, false));
        }
        // Desinstalar el juego (lo preparado en el teléfono; las partidas se conservan salvo que se pida) | uninstall the prepared game
        if (!SetupService.running && (GameSetup.packReady(this) || GameSetup.dataReady(this) || new java.io.File(getFilesDir(), "dm").exists()
                || new java.io.File(getFilesDir(), "exefs").exists() || new java.io.File(getFilesDir(), "setup").exists())) {
            // Los .nsp con los que se preparó el juego ya no hacen falta: se pueden borrar para liberar sitio | the .nsp files are no longer needed
            if (GameSetup.ready(this) && SetupService.extracted(this)) {
                android.content.SharedPreferences ss = getSharedPreferences(SetupService.PREFS, MODE_PRIVATE);
                if (ss.getString(SetupService.BASE, null) != null || ss.getString(SetupService.UPDATE, null) != null || ss.getString(SetupService.DLC, null) != null) {
                    Button del = button(t("Borrar los .nsp usados para instalar (liberar espacio)", "Delete the .nsp files used to install (free space)"), false);
                    del.setOnClickListener(v -> SetupActivity.confirmDeleteSources(this, this::recreate));
                    root.addView(del, gap(dp(10)));
                }
            }
            Button un = button(t("Desinstalar el juego", "Uninstall the game"), false);
            un.setOnClickListener(v -> confirmUninstall());
            root.addView(un, gap(dp(10)));
        }
        root.addView(label(t("VorteX Inferno no está afiliado a Blizzard Entertainment ni a Nintendo. No incluye nada del juego.",
                             "VorteX Inferno is not affiliated with Blizzard Entertainment or Nintendo. It includes no game content."), 12, DIM, false), gap(dp(14)));
        return scroll;
    }

    private void confirmUninstall() {
        java.io.File root = GameSetup.dataRoot(this);
        android.widget.CheckBox saves = new android.widget.CheckBox(this);
        saves.setText(t("Borrar también mis partidas guardadas", "Also delete my saved games"));
        saves.setPadding(dp(8), dp(8), dp(8), dp(8));
        LinearLayout box = new LinearLayout(this); box.setOrientation(LinearLayout.VERTICAL); box.setPadding(dp(20), dp(8), dp(20), 0);
        box.addView(saves);
        new android.app.AlertDialog.Builder(this)
            .setTitle(t("¿Desinstalar el juego?", "Uninstall the game?"))
            .setMessage(Lang.tf("Se borran el juego preparado y los datos extraídos (%s), unos 10 GB. "
                          + "Tus .nsp y tu prod.keys no se tocan. La app sigue instalada; para volver a jugar, «Preparar el juego».",
                          "The prepared game and the extracted data (%s), about 10 GB, are deleted. "
                          + "Your .nsp files and prod.keys are not touched. The app stays installed; to play again, \"Prepare the game\".", root == null ? "" : root.getAbsolutePath()))
            .setView(box)
            .setNegativeButton(t("Cancelar", "Cancel"), null)
            .setPositiveButton(t("Desinstalar", "Uninstall"), (d, w) -> {
                boolean alsoSaves = saves.isChecked();
                new Thread(() -> {
                    String err = null;
                    try { GameSetup.uninstall(this, alsoSaves); } catch (Exception e) { err = e.getMessage(); }
                    String fail = err;
                    ui.post(() -> {
                        android.widget.Toast.makeText(this, fail == null ? t("Juego desinstalado.", "Game uninstalled.") : t("No se pudo borrar todo: ", "Could not delete everything: ") + fail,
                                                      android.widget.Toast.LENGTH_LONG).show();
                        recreate();
                    });
                }, "vxi-uninstall").start();
            })
            .show();
    }

    private LinearLayout updatePanel;

    private void showUpdate(UpdateCheck.Found f) {
        if (isFinishing() || updatePanel == null) return;
        updatePanel.removeAllViews();
        updatePanel.addView(label(t("Nueva versión disponible: ", "New version available: ") + f.version + t("  (tienes ", "  (you have ") + BuildConfig.DM_VORTEX_VERSION + ")", 17, 0xffffd27f, true));
        updatePanel.addView(label(t("Para jugar en multijugador todos necesitáis la misma versión. Tus partidas y el juego preparado se conservan al actualizar.",
                                    "For multiplayer everyone needs the same version. Your saves and the prepared game are kept when updating."), 13, DIM, false));
        Button get = button(t("Descargar la actualización", "Download the update"), true);
        get.setOnClickListener(v -> { try { startActivity(new Intent(Intent.ACTION_VIEW, android.net.Uri.parse(f.url))); } catch (android.content.ActivityNotFoundException ignored) { } });
        updatePanel.addView(get, gap(dp(8)));
        updatePanel.setVisibility(View.VISIBLE);
    }

    private static boolean validAddr(String s) {
        int c = s.lastIndexOf(':'); if (c <= 0) return false;
        try { int p = Integer.parseInt(s.substring(c + 1)); return p > 0 && p < 65536; } catch (NumberFormatException e) { return false; }
    }

    private void updateNet() {
        int mode = netGroup.getCheckedRadioButtonId() - 100;
        hostPanel.setVisibility(mode == 1 ? View.VISIBLE : View.GONE);
        joinPanel.setVisibility(mode == 2 ? View.VISIBLE : View.GONE);
        if (mode == 1) {
            String ip = localIp();
            hostInfo.setText(Lang.tf("Tu partida se anuncia en la red local y otros pueden unirse (puerto %d). Tu IP: ", "Your game is announced on the local network and others can join (port %d). Your IP: ", GAME_PORT)
                + (ip == null ? t("sin red", "no network") : ip + ":" + GAME_PORT)
                + t("\nMientras hospedas, no salgas de la app ni apagues la pantalla: Android la suspende y los demás se desconectan.",
                    "\nWhile hosting, do not leave the app or turn the screen off: Android suspends it and the others get disconnected."));
        }
        if (mode == 2) startListening(); else stopListening();
        updateTabLabels();
        updatePublic();
    }

    // ---- Abrir a Internet (dm_online.h, por NetTools) | open to the Internet ----
    private void updatePublic() {
        if (publicBox == null) return;
        boolean want = publicBox.isChecked() && netGroup.getCheckedRadioButtonId() - 100 == 1;
        if (!want) {
            publicInfo.setVisibility(View.GONE); copyCode.setVisibility(View.GONE);
            if (opened != null && !opening) { opened = null; new Thread(() -> NetTools.close(GAME_PORT), "vxi-online").start(); }
            return;
        }
        publicInfo.setVisibility(View.VISIBLE);
        if (opened != null) { showOpen(opened); return; }
        if (opening) return;
        opening = true; publicInfo.setTextColor(DIM); publicInfo.setText(t("Abriendo el puerto en tu router…", "Opening the port on your router…")); copyCode.setVisibility(View.GONE);
        new Thread(() -> {
            NetTools.Open o = NetTools.open(GAME_PORT);
            ui.post(() -> { opening = false; opened = o; if (isFinishing()) return; updatePublic(); });
        }, "vxi-online").start();
    }
    private void showOpen(NetTools.Open o) {
        if (o.ok4 || o.ok6) {
            publicInfo.setTextColor(0xffffd27f);
            String txt = t("Código de partida: ", "Game code: ") + (o.ok4 ? o.code4 : o.code6);
            if (o.ok4 && o.ok6) txt += "  (IPv6: " + o.code6 + ")";
            if (!o.ok4) txt += "\n" + t("Solo IPv6: ", "IPv6 only: ") + o.why;
            txt += "\n" + t("Pásaselo a tu amigo por privado. Puedes jugar ya: el juego mantiene el puerto abierto mientras dure la partida.",
                            "Send it to your friend privately. You can play now: the game keeps the port open while the game lasts.");
            publicInfo.setText(txt); copyCode.setVisibility(View.VISIBLE);
        } else {
            publicInfo.setTextColor(0xffff8a7a);
            publicInfo.setText(Lang.tf("No se pudo: %s. Alternativa: una VPN entre los dos (Tailscale, ZeroTier) y la dirección manual.",
                                       "Could not: %s. Alternative: a VPN between both (Tailscale, ZeroTier) and the manual address.", o.why));
            copyCode.setVisibility(View.GONE);
        }
    }

    // ---- Unirse: contraseña y comprobación con el anfitrión antes de arrancar (como en Linux) | join: password and pre-check ----
    private void joinManual() {
        String addr = addrEdit.getText().toString().trim();
        if (addr.isEmpty() || (!NetTools.hasOnline() && !validAddr(addr))) { addrEdit.setError(t("Formato: 192.168.1.20:4000", "Format: 192.168.1.20:4000")); return; }
        prefs.edit().putString("net_addr", addr).apply();
        join(addr, false, addr);
    }
    private void join(String target, boolean lock, String label) {
        if (lock) askPass(target, label); else runCheck(target, null, label);
    }
    private void askPass(String target, String label) {
        EditText pe = new EditText(this); pe.setSingleLine(true); pe.setTextSize(18);   // colores del tema del diálogo | dialog theme colours
        pe.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_PASSWORD);
        pe.setFilters(new InputFilter[]{ new InputFilter.LengthFilter(PASS_MAX), CLEAN });
        new AlertDialog.Builder(this).setTitle(Lang.tf("Contraseña de «%s»", "Password for \"%s\"", label))
            .setMessage(t("Esta partida tiene contraseña. Pídesela al anfitrión.", "This game has a password. Ask the host for it."))
            .setView(pe)
            .setPositiveButton(t("Entrar", "Join"), (d, w) -> runCheck(target, pe.getText().toString(), label))
            .setNegativeButton(t("Cancelar", "Cancel"), null).show();
        pe.requestFocus();
    }
    private void runCheck(String target, String pass, String label) {
        AlertDialog busy = new AlertDialog.Builder(this).setTitle(t("Conectando…", "Connecting…"))
            .setMessage(t("Comprobando la partida con el anfitrión.", "Checking the game with the host.")).setCancelable(false).show();
        new Thread(() -> {
            NetTools.Check c = NetTools.check(target, pass);
            ui.post(() -> {
                busy.dismiss();
                if (isFinishing()) return;
                if (c.code == NetTools.OK) startJoin(target, pass);
                else if (c.code == NetTools.NEEDS_PASS) askPass(target, label);
                else if (c.code == NetTools.BAD_CODE) msg(t("Código no válido", "Invalid code"),
                        t("Revisa el código de partida (o la dirección): no se entiende o le falta alguna letra.", "Check the game code (or address): it can't be read or a character is missing."));
                else if (c.code == NetTools.REFUSED) msg(t("No se puede entrar", "Can't join"),
                        (c.why.isEmpty() ? "" : Character.toUpperCase(c.why.charAt(0)) + c.why.substring(1)) + ".");
                else new AlertDialog.Builder(this).setTitle(t("El anfitrión no responde", "The host does not answer"))
                        .setMessage(t("Puede que su juego aún esté cargando. Puedes unirte igualmente: el juego lo reintenta durante 10 minutos.",
                                      "Its game may still be loading. You can join anyway: the game keeps retrying for 10 minutes."))
                        .setPositiveButton(t("Unirse igualmente", "Join anyway"), (d, w) -> startJoin(target, pass))
                        .setNegativeButton(t("Volver", "Back"), null).show();
            });
        }, "vxi-check").start();
    }
    private void msg(String title, String body) { new AlertDialog.Builder(this).setTitle(title).setMessage(body).setPositiveButton("OK", null).show(); }
    private void startJoin(String target, String pass) {
        ArrayList<String> env = new ArrayList<>();
        if (pass != null && !pass.isEmpty()) env.add("DM_NET_PASS=" + pass);
        play(null, target, env);
    }

    // ---- Crear partida | host ----
    private void playHost() {
        String name = cleanName(nameEdit.getText().toString()), pass = passEdit.getText().toString();
        int lvl = LEVELS[Math.max(0, lvlSpin.getSelectedItemPosition())], max = maxSpin.getSelectedItemPosition() + 2;
        boolean keep = keepPass.isChecked(), pub = publicBox != null && publicBox.isChecked();
        SharedPreferences.Editor ed = prefs.edit().putString("net_name", name).putInt("net_minlvl", lvl).putInt("net_max", max).putBoolean("net_keeppass", keep).putBoolean("net_public", pub);
        if (keep) ed.putString("net_pass", pass); else ed.remove("net_pass");
        ed.apply();
        ArrayList<String> env = new ArrayList<>();
        env.add("DM_NET_NAME=" + name); env.add("DM_NET_MINLVL=" + lvl); env.add("DM_NET_MAX=" + max);
        if (!pass.isEmpty()) env.add("DM_NET_PASS=" + pass);
        if (pub) { env.add("DM_NET_PUBLIC=1"); playedPublic = true; }
        play(String.valueOf(GAME_PORT), null, env);
    }

    private static String localIp() {
        try {
            for (NetworkInterface n : Collections.list(NetworkInterface.getNetworkInterfaces())) {
                if (!n.isUp() || n.isLoopback()) continue;
                for (InetAddress a : Collections.list(n.getInetAddresses())) if (a instanceof Inet4Address) return a.getHostAddress();
            }
        } catch (Exception ignored) { }
        return null;
    }

    private void startListening() {
        if (listening) return;
        listening = true;
        WifiManager wifi = (WifiManager) getApplicationContext().getSystemService(Context.WIFI_SERVICE);
        if (wifi != null) { multicastLock = wifi.createMulticastLock("vxi-discovery"); multicastLock.setReferenceCounted(false); multicastLock.acquire(); }
        new Thread(() -> {
            try (DatagramSocket s = new DatagramSocket(null)) {
                s.setReuseAddress(true); s.setBroadcast(true); s.setSoTimeout(500); s.bind(new InetSocketAddress(ANNOUNCE_PORT));
                socket = s;
                byte[] buf = new byte[512];
                long lastAsk = 0;
                while (listening) {
                    long now = System.currentTimeMillis();
                    if (now - lastAsk >= 1000) { lastAsk = now; askForGames(s); }
                    DatagramPacket p = new DatagramPacket(buf, buf.length);
                    try { s.receive(p); } catch (java.net.SocketTimeoutException e) { continue; }
                    parse(p.getAddress().getHostAddress(), new String(p.getData(), 0, p.getLength(), StandardCharsets.UTF_8));
                }
            } catch (Exception e) {
                ui.post(() -> gamesEmpty.setText(Lang.tf("No se puede escuchar la red local (puerto %d): usa la dirección manual.",
                                                    "Cannot listen on the local network (port %d): use the manual address.", ANNOUNCE_PORT)));
            }
        }, "vxi-discovery").start();
        ui.post(refresh);
    }

    // Pregunta «VXIN?» cada segundo desde el mismo socket del 4001 (difusión general, la de cada interfaz y 127.0.0.1): los anfitriones
    // contestan con su anuncio directamente a esta IP y puerto. Android pierde mucha difusión aunque tenga el MulticastLock; la
    // respuesta directa no se pierde (docs/MULTIJUGADOR.md). Nuestra propia pregunta vuelve por la difusión, y parse() la ignora.
    // "VXIN?" query every second from the 4001 socket; hosts reply unicast, which Android does not drop like broadcast
    private static final byte[] QUERY = "VXIN?".getBytes(StandardCharsets.US_ASCII);
    private void askForGames(DatagramSocket s) {
        List<InetAddress> to = new ArrayList<>();
        try {
            to.add(InetAddress.getByName("255.255.255.255"));
            to.add(InetAddress.getByName("127.0.0.1"));
            for (NetworkInterface n : Collections.list(NetworkInterface.getNetworkInterfaces())) {
                if (!n.isUp() || n.isLoopback()) continue;
                for (java.net.InterfaceAddress ia : n.getInterfaceAddresses()) {
                    InetAddress bc = ia.getBroadcast();
                    if (bc != null && !to.contains(bc)) to.add(bc);
                }
            }
        } catch (Exception ignored) { }
        for (InetAddress a : to) {
            try { s.send(new DatagramPacket(QUERY, QUERY.length, a, ANNOUNCE_PORT)); } catch (Exception ignored) { }
        }
    }

    private void stopListening() {
        listening = false;
        ui.removeCallbacks(refresh);
        if (multicastLock != null && multicastLock.isHeld()) multicastLock.release();
        multicastLock = null;
    }

    private void parse(String ip, String msg) {
        String[] f = msg.trim().split("\\|", -1);
        if (f.length < 8 || !f[0].equals("VXIN")) return;
        Game g = new Game();
        try { g.proto = Integer.parseInt(f[1]); g.port = Integer.parseInt(f[2]); } catch (NumberFormatException e) { return; }
        g.ip = ip; g.inGame = f[3].equals("1"); g.elysium = f[4].equals("1"); g.full = f[5].equals("1"); g.name = f[6]; g.platform = f[7]; if (f.length > 8) g.version = f[8]; g.seen = System.currentTimeMillis();
        // v4: nombre_partida|dificultad|nivel_mín|jugadores|máximo|contraseña (docs/MULTIJUGADOR.md) | v4 fields
        try {
            if (f.length > 9) g.gname = cleanName(f[9]);
            if (f.length > 10) g.diff = Integer.parseInt(f[10]);
            if (f.length > 11) g.minlvl = Integer.parseInt(f[11]);
            if (f.length > 13) { g.players = Integer.parseInt(f[12]); g.max = Integer.parseInt(f[13]); } else if (f.length > 8) { g.max = 2; g.players = g.inGame ? 1 : 0; }   // anuncio sin esos campos (protocolo < 4): máximo 2
            if (f.length > 14) g.lock = f[14].equals("1");
        } catch (NumberFormatException ignored) { }
        games.put(ip + ":" + g.port, g);
    }

    // Sin mayúsculas ni tildes, para buscar | folded for searching
    private static String fold(String s) { return Normalizer.normalize(s, Normalizer.Form.NFD).replaceAll("\\p{M}", "").toLowerCase(Locale.ROOT); }

    private void showGames() {
        long now = System.currentTimeMillis();
        List<Game> all = new ArrayList<>();
        synchronized (games) { games.values().removeIf(g -> now - g.seen > LIST_TTL_MS); all.addAll(games.values()); }
        // Filtros: dificultad (las que aún eligen pasan siempre) y nombre de partida o de personaje | filters: difficulty and name
        int df = diffSpin == null ? 0 : diffSpin.getSelectedItemPosition();
        String q = searchEdit == null ? "" : fold(searchEdit.getText().toString().trim());
        List<Game> list = new ArrayList<>();
        for (Game g : all) {
            if (df > 0 && g.diff >= 0 && g.diff != df - 1) continue;
            if (!q.isEmpty() && !fold(g.gname).contains(q) && !fold(g.name).contains(q)) continue;
            list.add(g);
        }
        // No rehacer los botones si no ha cambiado nada (perdería el foco del mando) | don't rebuild unchanged rows (the controller would lose focus)
        StringBuilder sig = new StringBuilder();
        for (Game g : list) sig.append(g.ip).append(g.port).append(g.inGame).append(g.full).append(g.name).append(g.version).append(g.gname).append(g.diff)
                               .append(g.minlvl).append(g.players).append(g.max).append(g.lock).append(';');
        if (sig.toString().equals(gamesList.getTag())) return;
        gamesList.setTag(sig.toString());
        gamesList.removeAllViews();
        gamesEmpty.setVisibility(list.isEmpty() ? View.VISIBLE : View.GONE);
        gamesEmpty.setText(all.isEmpty() ? t("Buscando partidas…", "Looking for games…") : t("Ninguna partida con esos filtros.", "No game matches those filters."));
        String[] dn = {t("Normal", "Normal"), t("Pesadilla", "Nightmare"), t("Infierno", "Hell")};
        for (Game g : list) {
            String title = !g.gname.isEmpty() ? g.gname : g.name.isEmpty() ? "?" : Lang.tf("Partida de %s", "%s's game", g.name);
            StringBuilder d = new StringBuilder(title);
            if (g.lock) d.append("  🔒");
            d.append("  ·  ").append(g.diff >= 0 && g.diff < 3 ? dn[g.diff] : t("eligiendo…", "choosing…"));
            if (g.max > 0) d.append("  ·  ").append(g.players).append('/').append(g.max);
            if (g.minlvl > 0) d.append("  ·  ").append(Lang.tf("nivel %d+", "level %d+", g.minlvl));
            if (g.elysium) d.append("  ·  Elysium");
            d.append("  ·  ").append(g.platform).append("  ·  ").append(g.full ? t("llena", "full") : g.inGame ? t("en partida", "in game") : t("en el menú", "in the menu"));
            if (!g.compatible()) d.append("  ·  ").append(t("otra versión: ", "other version: ")).append(g.version.isEmpty() ? t("antigua", "old") : g.version);
            Button bt = button(d.toString(), false);
            bt.setEnabled(!g.full && g.compatible());
            if (!g.inGame || !bt.isEnabled()) bt.setAlpha(0.55f);
            bt.setOnClickListener(v -> join(g.ip.contains(":") ? "[" + g.ip + "]:" + g.port : g.ip + ":" + g.port, g.lock, title));
            gamesList.addView(bt, gap(dp(6)));
        }
    }

    // ---- Driver gráfico | graphics driver ----
    private void fillDrivers(String keep) {
        if (drvSpin == null) return;
        drvList = VkDrivers.list(this);
        String[] items = new String[drvList.size() + 1]; items[0] = VkDrivers.mali() ? t("Del sistema", "System") : t("Del sistema (recomendado)", "System (recommended)");
        int sel = 0;
        for (int k = 0; k < drvList.size(); k++) {
            VkDrivers.Driver d = drvList.get(k);
            items[k + 1] = VkDrivers.isBuiltin(d) ? Lang.tf("%s (integrado, recomendado)", "%s (bundled, recommended)", d.title()) : d.title();
            if (d.dir.equals(keep)) sel = k + 1;
        }
        Spinner fresh = spinner(items, 17);
        ArrayAdapter<?> a = (ArrayAdapter<?>) fresh.getAdapter(); drvSpin.setAdapter(a); drvSpin.setSelection(sel);
        updateDriverInfo();
    }
    private VkDrivers.Driver selectedDriver() {
        if (drvSpin == null) return null; int p = drvSpin.getSelectedItemPosition();
        return p > 0 && p <= drvList.size() ? drvList.get(p - 1) : null;
    }
    private void updateDriverInfo() {
        VkDrivers.Driver d = selectedDriver();
        boolean del = d != null && !VkDrivers.isBuiltin(d);   // el integrado no se quita | the bundled one cannot be removed
        if (drvDel != null) { drvDel.setEnabled(del); drvDel.setAlpha(del ? 1f : 0.5f); }
        if (drvInfo != null) drvInfo.setText(d == null ? t("El que trae tu consola o móvil.", "The one your console or phone comes with.")
                : VkDrivers.isBuiltin(d) ? t("Driver libre de Mesa para GPU Mali, incluido en la app. Es experimental.", "Mesa's open driver for Mali GPUs, included in the app. It is experimental.")
                : (d.description.isEmpty() ? d.lib : d.description));
    }
    @Override protected void onActivityResult(int req, int res, Intent data) {
        super.onActivityResult(req, res, data);
        if (req != REQ_DRIVER || res != RESULT_OK || data == null || data.getData() == null) return;
        android.net.Uri uri = data.getData();
        android.widget.Toast.makeText(this, t("Instalando el driver…", "Installing the driver…"), android.widget.Toast.LENGTH_SHORT).show();
        new Thread(() -> {
            VkDrivers.Driver d = null; String err = null;
            try { d = VkDrivers.install(this, uri); } catch (Exception e) { err = String.valueOf(e.getMessage()); }
            final VkDrivers.Driver dd = d; final String ee = err;
            ui.post(() -> {
                if (isFinishing()) return;
                if (dd == null) {
                    new android.app.AlertDialog.Builder(this).setTitle(t("No se pudo instalar", "Could not install"))
                            .setMessage(t("No parece un paquete de driver de AdrenoTools (falta meta.json o la biblioteca que indica).",
                                          "It does not look like an AdrenoTools driver package (meta.json or the library it names is missing).") + "\n\n" + ee)
                            .setPositiveButton("OK", null).show();
                    return;
                }
                prefs.edit().putString("vk_driver", dd.dir).apply();
                fillDrivers(dd.dir);
                android.widget.Toast.makeText(this, Lang.tf("Driver instalado: %s", "Driver installed: %s", dd.title()), android.widget.Toast.LENGTH_LONG).show();
            });
        }, "vxi-driver").start();
    }

    private void play(String host, String join, List<String> netEnv) {
        int li = langSpinner.getSelectedItemPosition();
        SharedPreferences.Editor ed = prefs.edit().putInt("lang", li);
        ArrayList<String> env = new ArrayList<>();
        String glyph = null, deadzone = null;
        for (int k = 0; k < OPTS.length; k++) {
            Opt o = OPTS[k]; int v = optSpin[k].getSelectedItemPosition(); String val = o.val[v];
            ed.putInt("opt_" + o.key, v);
            if (o.key.equals("glyph")) glyph = val;
            else if (o.key.equals("deadzone")) deadzone = val;
            else if (!val.isEmpty() && o.key.equals("res")) env.add("DM_GAME_RES=" + resolution(Integer.parseInt(val)));
            else if (!val.isEmpty() && o.env != null) env.add(o.env + "=" + val);
        }
        if (drvSpin != null) {
            VkDrivers.Driver d = selectedDriver(); String dir = d == null ? "" : d.dir;
            // Solo se guarda si el usuario lo ha cambiado: así, sin elegir nada, una Mali pasa al integrado en cuanto esté copiado
            // Saved only once the user changed it: with nothing chosen, a Mali switches to the bundled one as soon as it is copied
            if (prefs.contains("vk_driver") || !dir.equals(driverPref())) ed.putString("vk_driver", dir);
            env.addAll(VkDrivers.env(this, dir));
            if (VkDrivers.isBuiltin(d)) prefs.edit().putBoolean("drv_pending", true).commit();
        }
        ed.apply();
        if (netEnv != null) env.addAll(netEnv);
        stopListening();
        Intent i = new Intent(this, DmActivity.class);
        if (host != null) i.putExtra(EXTRA_NET_HOST, host);
        if (join != null) i.putExtra(EXTRA_NET_JOIN, join);
        if (li > 0) i.putExtra(EXTRA_GAME_LANG, LANG_VAL[li]);
        if (glyph != null && !glyph.isEmpty()) i.putExtra(EXTRA_PAD_GLYPH, glyph);
        if (deadzone != null) i.putExtra(EXTRA_DEADZONE, deadzone);
        i.putExtra(EXTRA_ENV, env.toArray(new String[0]));
        startActivity(i);
        finish();
    }

    // Lado corto → AnchoxAlto con la proporción de la pantalla (16:9 o más ancha), múltiplo de 8: lo mismo que Linux (launcher_linux.c apply)
    // Short side → WxH at the screen aspect (16:9 or wider), multiple of 8: the same as Linux
    private String resolution(int h) {
        android.graphics.Rect b = getWindowManager().getMaximumWindowMetrics().getBounds();
        double a = 16.0 / 9, w = Math.max(b.width(), b.height()), hh = Math.min(b.width(), b.height());
        if (hh > 0 && w / hh > a + 0.01) a = w / hh;
        return (int) Math.round(h * a / 8) * 8 + "x" + h;
    }

    @Override protected void onDestroy() {
        stopListening();
        // Si se abrió el puerto y al final no se juega abierto a Internet, se cierra (como en Linux) | close the router port if unused
        if (opened != null && !playedPublic) { opened = null; new Thread(() -> NetTools.close(GAME_PORT), "vxi-online").start(); }
        super.onDestroy();
    }
}
