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
import android.widget.ArrayAdapter;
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
        new Opt("deadzone", null, "Zona muerta de los sticks", "Stick deadzone",
            "Súbela si el personaje se mueve solo; bájala si al stick le cuesta reaccionar.", "Raise it if the character moves on its own; lower it if the stick feels slow to react.",
            new String[]{"5 %", "10 %", "15 %", "20 %", "25 %"}, new String[]{"5%", "10%", "15%", "20%", "25%"}, new String[]{"5", "10", "15", "20", "25"}, 2),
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

    // Partidas anunciadas en la red local (VXIN|proto|puerto|en_partida|elysium|lleno|personaje|plataforma|versión), por ip:puerto
    // Games announced on the local network, keyed by ip:port
    private static final class Game { String ip, name, platform, version = ""; int port, proto; boolean inGame, elysium, full; long seen;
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
                adv.setOnClickListener(v -> play(null, null));
                sp.addView(adv);
            }
            prep.requestFocus();
        }

        // Idioma del juego | Game language
        LinearLayout lp = panel(); root.addView(lp, gap(dp(16)));
        lp.addView(label(t("Idioma del juego", "Game language"), 18, TEXT, true));
        langSpinner = new Spinner(this);
        ArrayAdapter<String> a = new ArrayAdapter<String>(this, android.R.layout.simple_spinner_item, t(LANG_ES, LANG_EN)) {
            @Override public View getView(int pos, View cv, android.view.ViewGroup parent) { TextView v = (TextView) super.getView(pos, cv, parent); v.setTextColor(TEXT); v.setTextSize(18); return v; }
        };
        a.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
        langSpinner.setAdapter(a);
        langSpinner.setSelection(Math.max(0, Math.min(LANG_VAL.length - 1, prefs.getInt("lang", 0))));
        lp.addView(langSpinner);
        lp.addView(label(t("Texto y voces a la vez. Las voces van en ese idioma si tus archivos las traen; si no, en inglés.",
                           "Text and voices together. Voices use that language when your files include it, otherwise English."), 13, DIM, false));

        // Opciones (como en Linux) | options (as on Linux)
        LinearLayout op = panel(); root.addView(op, gap(dp(12)));
        op.addView(label(t("Opciones", "Options"), 18, TEXT, true));
        for (int k = 0; k < OPTS.length; k++) {
            Opt o = OPTS[k];
            op.addView(label(t(o.es, o.en), 16, TEXT, false), gap(dp(10)));
            Spinner sp = new Spinner(this);
            ArrayAdapter<String> oa = new ArrayAdapter<String>(this, android.R.layout.simple_spinner_item, t(o.itEs, o.itEn)) {
                @Override public View getView(int pos, View cv, android.view.ViewGroup parent) { TextView v = (TextView) super.getView(pos, cv, parent); v.setTextColor(TEXT); v.setTextSize(17); return v; }
            };
            oa.setDropDownViewResource(android.R.layout.simple_spinner_dropdown_item);
            sp.setAdapter(oa);
            sp.setSelection(Math.max(0, Math.min(o.val.length - 1, prefs.getInt("opt_" + o.key, o.def))));
            op.addView(sp);
            op.addView(label(t(o.helpEs, o.helpEn), 12, DIM, false));
            optSpin[k] = sp;
        }

        // Multijugador | Multiplayer
        LinearLayout np = panel(); root.addView(np, gap(dp(12)));
        np.addView(label(t("Multijugador (experimental)", "Multiplayer (experimental)"), 18, TEXT, true));
        netGroup = new RadioGroup(this); netGroup.setOrientation(RadioGroup.HORIZONTAL);
        String[] opts = {t("No", "No"), t("Crear partida", "Host a game"), t("Unirse", "Join a game")};
        for (int i = 0; i < opts.length; i++) {
            RadioButton r = new RadioButton(this); r.setText(opts[i]); r.setTextColor(TEXT); r.setTextSize(18); r.setId(100 + i);
            r.setButtonTintList(android.content.res.ColorStateList.valueOf(RED)); r.setPadding(dp(4), 0, dp(24), 0);
            netGroup.addView(r);
        }
        np.addView(netGroup);

        hostPanel = new LinearLayout(this); hostPanel.setOrientation(LinearLayout.VERTICAL);
        hostInfo = label("", 14, DIM, false); hostPanel.addView(hostInfo);
        np.addView(hostPanel);

        joinPanel = new LinearLayout(this); joinPanel.setOrientation(LinearLayout.VERTICAL);
        joinPanel.addView(label(t("Partidas en tu red local (se actualiza sola)", "Games on your local network (updates by itself)"), 15, TEXT, false), gap(dp(8)));
        gamesList = new LinearLayout(this); gamesList.setOrientation(LinearLayout.VERTICAL); joinPanel.addView(gamesList);
        gamesEmpty = label(t("Buscando partidas…", "Looking for games…"), 14, DIM, false); joinPanel.addView(gamesEmpty);
        joinPanel.addView(label(t("Tu versión: ", "Your version: ") + BuildConfig.DM_VORTEX_VERSION, 12, DIM, false));
        joinPanel.addView(label(t("O escribe la dirección (IP:puerto), por ejemplo por Tailscale o ZeroTier:",
                                  "Or type the address (IP:port), for example over Tailscale or ZeroTier:"), 14, DIM, false), gap(dp(10)));
        LinearLayout row = new LinearLayout(this); row.setOrientation(LinearLayout.HORIZONTAL); row.setGravity(Gravity.CENTER_VERTICAL);
        addrEdit = new EditText(this); addrEdit.setTextColor(TEXT); addrEdit.setTextSize(18); addrEdit.setSingleLine(true);
        addrEdit.setInputType(InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_VARIATION_URI);
        addrEdit.setText(prefs.getString("net_addr", "192.168.1.2:" + GAME_PORT));
        row.addView(addrEdit, new LinearLayout.LayoutParams(0, -2, 1));
        Button joinAddr = button(t("Unirse a esta dirección", "Join this address"), false);
        joinAddr.setOnClickListener(v -> { String addr = addrEdit.getText().toString().trim(); if (validAddr(addr)) { prefs.edit().putString("net_addr", addr).apply(); play(null, addr); } else addrEdit.setError(t("Formato: 192.168.1.20:4000", "Format: 192.168.1.20:4000")); });
        row.addView(joinAddr);
        joinPanel.addView(row);
        np.addView(joinPanel);

        netGroup.setOnCheckedChangeListener((g, id) -> updateNet());
        netGroup.check(100);   // como en Linux, siempre empieza en «No» | as on Linux, always starts at "No"

        Button play = button(t("Jugar", "Play"), true); play.setTextSize(22);
        play.setOnClickListener(v -> {
            int mode = netGroup.getCheckedRadioButtonId() - 100;
            if (mode == 1) play(String.valueOf(GAME_PORT), null);
            else if (mode == 2) { String addr = addrEdit.getText().toString().trim(); if (validAddr(addr)) { prefs.edit().putString("net_addr", addr).apply(); play(null, addr); } }
            else play(null, null);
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
        games.put(ip + ":" + g.port, g);
    }

    private void showGames() {
        long now = System.currentTimeMillis();
        List<Game> list = new ArrayList<>();
        synchronized (games) { games.values().removeIf(g -> now - g.seen > LIST_TTL_MS); list.addAll(games.values()); }
        // No rehacer los botones si no ha cambiado nada (perdería el foco del mando) | don't rebuild unchanged rows (the controller would lose focus)
        StringBuilder sig = new StringBuilder();
        for (Game g : list) sig.append(g.ip).append(g.port).append(g.inGame).append(g.full).append(g.name).append(g.version).append(';');
        if (sig.toString().equals(gamesList.getTag())) return;
        gamesList.setTag(sig.toString());
        gamesList.removeAllViews();
        gamesEmpty.setVisibility(list.isEmpty() ? View.VISIBLE : View.GONE);
        for (Game g : list) {
            String state = g.full ? t("llena", "full") : g.inGame ? t("en partida", "in game") : t("en el menú", "in the menu");
            Button bt = button((g.name.isEmpty() ? "?" : g.name) + "  ·  " + g.ip + ":" + g.port + "  ·  " + g.platform + "  ·  " + state + (g.elysium ? "  ·  Elysium" : "")
                    + (g.compatible() ? "" : "  ·  " + t("otra versión: ", "other version: ") + (g.version.isEmpty() ? t("antigua", "old") : g.version)), false);
            bt.setEnabled(!g.full && g.compatible());
            bt.setOnClickListener(v -> play(null, g.ip + ":" + g.port));
            gamesList.addView(bt, gap(dp(6)));
        }
    }

    private void play(String host, String join) {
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
        ed.apply();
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

    @Override protected void onDestroy() { stopListening(); super.onDestroy(); }
}
