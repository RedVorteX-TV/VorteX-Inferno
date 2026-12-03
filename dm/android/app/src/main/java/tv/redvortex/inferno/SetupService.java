package tv.redvortex.inferno;

// Constructor del juego en el teléfono (servicio en primer plano, sigue aunque cierres la pantalla del launcher):
//   1. Extrae de TUS .nsp (juego base + actualización 1.0.35.0) con TU prod.keys el ExeFS y los archivos de datos (lector nativo libpackbuild;
//      cada archivo se comprueba con su SHA-256 de la versión 3.4.95035 mientras se escribe). El .nsp del DLC Reign of the Warlock solo se
//      comprueba (es el comprobante de compra; su contenido ya va en los datos de la actualización).
//   2. Ejecuta los pasos del paquete (dm/tools/pack_steps.py en el Python que lleva el APK): reescribir el programa, tablas, overlay y sombreadores.
//   3. Coloca el paquete en files/dm y marca los datos como completos. Nada sale del teléfono.
// On-phone game builder (foreground service): extracts ExeFS and the data archives from YOUR .nsp files with YOUR prod.keys (each file checked
// against its SHA-256 while written), checks the Reign of the Warlock DLC package, runs the pack steps in the APK's Python, and installs the
// pack in files/dm. Nothing leaves the phone.

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.ServiceInfo;
import android.content.res.AssetManager;
import android.net.Uri;
import android.os.IBinder;
import android.os.ParcelFileDescriptor;
import android.os.PowerManager;
import java.io.BufferedReader;
import java.io.File;
import java.io.FileNotFoundException;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.HashMap;
import java.util.HashSet;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Locale;
import java.util.Map;
import java.util.Set;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;
import org.json.JSONException;
import org.json.JSONObject;

public class SetupService extends Service {
    static final String PREFS = "setup", BASE = "base", UPDATE = "update", DLC = "dlc", KEYS = "keys";
    private static final String CHANNEL = "vxi-setup";
    private static final int NOTE = 7;
    static final String[] STEPS = {"rewrite", "art", "overlay", "shaders"};

    enum Phase { IDLE, CHECK, EXTRACT, STEPS, INSTALL, DONE, FAILED, CANCELLED }

    // Estado que lee la pantalla (SetupActivity) | state the screen reads
    static volatile Phase phase = Phase.IDLE;
    static volatile int percent;
    static volatile String detail = "", error = "";
    static volatile boolean running;
    private static volatile boolean cancel;
    private static volatile long readerHandle;
    private static volatile Process steps;

    private PowerManager.WakeLock wake;

    static void start(Context c) {
        if (running) return;
        running = true; cancel = false; phase = Phase.CHECK; percent = 0; detail = ""; error = "";
        c.startForegroundService(new Intent(c, SetupService.class));
    }

    static void stop() {
        cancel = true;
        long h = readerHandle;
        if (h != 0) PackReader.nativeCancel(h);
        Process p = steps;
        if (p != null) { try { p.getOutputStream().close(); } catch (IOException ignored) { } p.destroyForcibly(); }
    }

    static boolean es() { return Locale.getDefault().getLanguage().equals("es"); }
    static String t(String spanish, String english) { return es() ? spanish : english; }

    @Override public IBinder onBind(Intent i) { return null; }

    @Override public int onStartCommand(Intent intent, int flags, int id) {
        NotificationManager nm = getSystemService(NotificationManager.class);
        nm.createNotificationChannel(new NotificationChannel(CHANNEL, t("Preparar el juego", "Game setup"), NotificationManager.IMPORTANCE_LOW));
        startForeground(NOTE, note(t("Preparando el juego…", "Preparing the game…"), 0), ServiceInfo.FOREGROUND_SERVICE_TYPE_DATA_SYNC);
        wake = getSystemService(PowerManager.class).newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "vxi:setup");
        wake.acquire(6 * 3600 * 1000L);
        new Thread(this::job, "vxi-setup").start();
        return START_NOT_STICKY;
    }

    private Notification note(String text, int pct) {
        PendingIntent open = PendingIntent.getActivity(this, 0, new Intent(this, SetupActivity.class), PendingIntent.FLAG_IMMUTABLE);
        return new Notification.Builder(this, CHANNEL).setSmallIcon(android.R.drawable.stat_sys_download).setContentTitle("VorteX Inferno")
            .setContentText(text).setProgress(100, pct, pct <= 0).setOngoing(true).setContentIntent(open).build();
    }

    private long lastNote;
    private void progress(Phase ph, int pct, String text) {
        phase = ph; percent = pct; detail = text;
        long now = System.currentTimeMillis();
        if (now - lastNote > 1000) { lastNote = now; getSystemService(NotificationManager.class).notify(NOTE, note(text, pct)); }
    }

    private static final class Fail extends Exception { Fail(String m) { super(m); } }

    private void job() {
        try {
            run();
            phase = Phase.DONE; percent = 100; detail = t("¡Juego preparado!", "Game ready!");
        } catch (Fail f) {
            if (cancel) { phase = Phase.CANCELLED; error = t("Cancelado. Puedes continuar más tarde.", "Cancelled. You can continue later."); }
            else { phase = Phase.FAILED; error = f.getMessage(); }
        } catch (Throwable e) {
            phase = cancel ? Phase.CANCELLED : Phase.FAILED;
            error = cancel ? t("Cancelado. Puedes continuar más tarde.", "Cancelled. You can continue later.") : e.toString();
            android.util.Log.e("vxi", "setup", e);
        } finally {
            running = false; readerHandle = 0; steps = null;
            if (wake != null && wake.isHeld()) wake.release();
            stopForeground(STOP_FOREGROUND_REMOVE);
            if (phase != Phase.CANCELLED) chime();
            NotificationManager nm = getSystemService(NotificationManager.class);
            nm.notify(NOTE + 1, new Notification.Builder(this, CHANNEL).setSmallIcon(android.R.drawable.stat_sys_download_done).setContentTitle("VorteX Inferno")
                .setContentText(phase == Phase.DONE ? t("Juego preparado. ¡A jugar!", "Game ready. Have fun!") : error).setAutoCancel(true)
                .setContentIntent(PendingIntent.getActivity(this, 1, new Intent(this, phase == Phase.DONE ? LauncherActivity.class : SetupActivity.class), PendingIntent.FLAG_IMMUTABLE)).build());
            stopSelf();
        }
    }

    // Sonido de notificación al terminar (bien o con error; al cancelar no, porque lo ha hecho el jugador). Suena aunque no se
    // haya dado permiso de notificaciones, con el volumen de notificaciones del sistema (en silencio o «No molestar», no suena).
    // Notification sound when setup ends (done or failed, not when cancelled), at the system notification volume
    private static android.media.Ringtone ding;   // referencia viva mientras suena | kept alive while it plays
    private void chime() {
        try {
            android.media.AudioManager am = getSystemService(android.media.AudioManager.class);
            if (am != null && am.getRingerMode() != android.media.AudioManager.RINGER_MODE_NORMAL) return;
            android.net.Uri u = android.media.RingtoneManager.getDefaultUri(android.media.RingtoneManager.TYPE_NOTIFICATION);
            android.media.Ringtone r = u == null ? null : android.media.RingtoneManager.getRingtone(this, u);
            if (r == null) return;
            r.setAudioAttributes(new android.media.AudioAttributes.Builder().setUsage(android.media.AudioAttributes.USAGE_NOTIFICATION_EVENT)
                    .setContentType(android.media.AudioAttributes.CONTENT_TYPE_SONIFICATION).build());
            ding = r; r.play();
        } catch (Exception e) { android.util.Log.w("vxi", "chime", e); }
    }

    // ------------------------------------------------------------------ 0. archivos del jugador | the player's files
    private ParcelFileDescriptor open(String key) throws Fail {
        String u = getSharedPreferences(PREFS, MODE_PRIVATE).getString(key, null);
        if (u == null) throw new Fail(t("Falta un archivo: vuelve a elegir tus archivos.", "A file is missing: pick your files again."));
        try { return getContentResolver().openFileDescriptor(Uri.parse(u), "r"); }
        catch (FileNotFoundException | SecurityException e) { throw new Fail(t("No puedo abrir uno de tus archivos (¿lo has movido o borrado?). Vuelve a elegirlos.", "Cannot open one of your files (moved or deleted?). Pick them again.")); }
    }

    static byte[] readKeys(Context c, Uri u) throws IOException {
        try (InputStream in = c.getContentResolver().openInputStream(u)) {
            if (in == null) throw new IOException("keys");
            byte[] b = in.readNBytes(1 << 20);
            if (in.read() >= 0) throw new IOException("keys too large");
            return b;
        }
    }

    static String explain(String err) {
        String id = err == null ? "" : err.split("\t", 2)[0], what = err != null && err.contains("\t") ? err.split("\t", 2)[1] : "";
        switch (id) {
            case "PB-KEYMISSING": case "PB-KEYWRONG": return t("Tu prod.keys no sirve para este juego (le faltan claves o son de otra consola/versión de firmware). Usa el prod.keys sacado de tu consola actualizada.",
                                                              "Your prod.keys does not work for this game (missing keys or from another console/firmware). Use the prod.keys dumped from your up-to-date console.");
            case "PB-TICKET": return what.equals("personal") ? t("El .nsp tiene un ticket personalizado (ligado a otra consola): no se puede abrir con estas claves.", "The .nsp has a personalized ticket (tied to another console): it cannot be opened with these keys.")
                                                             : t("Al .nsp le falta el ticket con la clave del título.", "The .nsp lacks the ticket with the title key.");
            case "PB-NOBASE": return t("El juego base no es de Diablo II: Resurrected.", "The base game is not Diablo II: Resurrected.");
            case "PB-NOUPDATE": return t("La actualización no es de Diablo II: Resurrected.", "The update is not Diablo II: Resurrected.");
            case "PB-NOTGAME": return what.startsWith("program") || what.startsWith("data") || what.startsWith("update")
                ? t("La actualización no es la 1.0.35.0 (v2293760). VorteX Inferno solo funciona con esa versión.", "The update is not 1.0.35.0 (v2293760). VorteX Inferno only works with that version.")
                : t("Uno de los archivos no es de Diablo II: Resurrected (" + what + ").", "One of the files is not Diablo II: Resurrected (" + what + ").");
            case "PB-DAMAGED": return t("Uno de tus .nsp está dañado o incompleto (" + what + "). Vuelve a copiarlo o a sacarlo de la consola.", "One of your .nsp files is damaged or incomplete (" + what + "). Copy or dump it again.");
            case "PB-SOURCE": return t("No puedo leer uno de tus archivos (" + what + ").", "Cannot read one of your files (" + what + ").");
            case "PB-CANCEL": return t("Cancelado.", "Cancelled.");
            case "PB-IO": return what.equals("output folder") ? t("No se puede escribir: ¿queda espacio libre?", "Cannot write: is there free space?") : t("Error de lectura/escritura (" + what + ").", "Read/write error (" + what + ").");
            default: return (err == null ? "?" : err.replace('\t', ' '));
        }
    }

    // ------------------------------------------------------------------ trabajo | the job
    static File exefs(Context c) { return new File(c.getFilesDir(), "exefs"); }

    // Ya extraído antes (ExeFS en files/exefs y los datos completos): al actualizar la app solo se rehacen los pasos, sin pedir los .nsp
    // Extracted before: after an app update only the steps are redone, without asking for the .nsp files again
    static boolean extracted(Context c) { return GameSetup.dataReady(c) && new File(exefs(c), "main").isFile() && new File(exefs(c), "sdk").isFile(); }

    // El paquete y las herramientas van siempre en la memoria interna (~1,5 GB mientras se prepara) | the pack and tools always use internal storage
    private void checkInternal() throws Fail {
        long free = getFilesDir().getUsableSpace();
        if (free < (1500L << 20))
            throw new Fail(t("La memoria interna necesita unos 1,6 GB libres para preparar el juego (hay " + GameSetup.gb(free) + "), aunque los datos vayan a otro sitio.",
                             "Internal storage needs about 1.6 GB free to prepare the game (there is " + GameSetup.gb(free) + "), even if the data goes elsewhere."));
    }

    private void run() throws Exception {
        File work = GameSetup.work(this), data = GameSetup.data(this), exefs = exefs(this);
        if (data == null) throw new Fail(t("No hay almacenamiento disponible.", "No storage available."));
        if (!GameSetup.privateRoot(this, GameSetup.dataRoot(this)) && !android.os.Environment.isExternalStorageManager())
            throw new Fail(t("Para instalar en esa carpeta hace falta el permiso de acceso a todos los archivos. Dáselo o elige otra ubicación.",
                             "Installing in that folder needs all-files access. Grant it or choose another location."));
        if (extracted(this)) checkInternal();
        for (File d : new File[]{work, data, exefs}) if (!d.isDirectory() && !d.mkdirs()) throw new Fail(t("No puedo crear las carpetas de trabajo.", "Cannot create the work folders."));
        if (!extracted(this)) {
            SharedPreferences sp = getSharedPreferences(PREFS, MODE_PRIVATE);
            // 1. Comprobar los archivos: el DLC Reign of the Warlock es el comprobante de compra | check the files: the DLC is the proof of purchase
            progress(Phase.CHECK, 0, t("Comprobando tus archivos…", "Checking your files…"));
            byte[] keys;
            try { keys = readKeys(this, Uri.parse(sp.getString(KEYS, ""))); }
            catch (Exception e) { throw new Fail(t("No puedo leer tu prod.keys.", "Cannot read your prod.keys.")); }
            try (ParcelFileDescriptor dlc = open(DLC)) {
                String r = PackReader.nativeProbe(dlc.getFd(), dlc.getStatSize(), keys, null);
                if (r == null || !r.startsWith("addon\t"))
                    throw new Fail(r != null && r.startsWith("PB-") ? explain(r) : t("El archivo del DLC no es Reign of the Warlock de Diablo II: Resurrected.", "The DLC file is not Diablo II: Resurrected's Reign of the Warlock."));
            }
            if (cancel) throw new Fail("");
            // 2. Extraer | extract
            extract(keys, exefs, data, new File(data, ".extracted"));
            java.util.Arrays.fill(keys, (byte) 0);
            if (cancel) throw new Fail("");
        }
        // 3. Pasos del paquete | pack steps
        File stage = runSteps(work, exefs, data);
        if (cancel) throw new Fail("");
        // 4. Colocar | install
        progress(Phase.INSTALL, 99, t("Colocando el juego…", "Installing the game…"));
        install(stage, work);
    }

    private void extract(byte[] keys, File exefs, File data, File journal) throws Exception {
        String units = PackReader.nativeUnits(null);
        if (units == null || units.startsWith("PB-")) throw new Fail(explain(units));
        // unidad → bytes (una unidad puede tener varios archivos) | unit → bytes
        Map<String, Long> size = new LinkedHashMap<>();
        for (String line : units.split("\n")) { String[] f = line.split("\t"); size.merge(f[0], Long.parseLong(f[3]), Long::sum); }
        long total = 0; for (long v : size.values()) total += v;
        Set<String> done = new HashSet<>();
        String j = GameSetup.read(journal);
        if (j != null) for (String l : j.split("\n")) if (!l.isEmpty()) done.add(l);
        long need = 0; for (Map.Entry<String, Long> e : size.entrySet()) if (!done.contains(e.getKey())) need += e.getValue();
        long free = data.getUsableSpace();
        if (free < need + (200L << 20))
            throw new Fail(t("No hay espacio suficiente donde has elegido instalarlo: hacen falta unos " + GameSetup.gb(need + (200L << 20)) + " libres y hay " + GameSetup.gb(free) + ".",
                             "Not enough space where you chose to install it: about " + GameSetup.gb(need + (200L << 20)) + " free is needed and there is " + GameSetup.gb(free) + "."));
        checkInternal();
        try (ParcelFileDescriptor base = open(BASE); ParcelFileDescriptor upd = open(UPDATE)) {
            String[] err = new String[1];
            long h = PackReader.nativeOpen(base.getFd(), upd.getFd(), keys, null, err);
            if (h == 0) throw new Fail(explain(err[0]));
            readerHandle = h;
            try {
                long before = 0; for (String u : done) before += size.getOrDefault(u, 0L);
                final long[] base0 = {before}; final long tot = total;
                for (Map.Entry<String, Long> e : size.entrySet()) {
                    if (cancel) throw new Fail("");
                    String unit = e.getKey();
                    if (done.contains(unit)) continue;
                    String r = PackReader.nativeExtract(h, unit, exefs.getPath(), data.getPath(), (bytes, file) ->
                        progress(Phase.EXTRACT, (int) ((base0[0] + bytes) * 100 / tot), t("Extrayendo ", "Extracting ") + file));
                    if (r == null || !r.isEmpty()) throw new Fail(cancel ? "" : explain(r));
                    base0[0] += e.getValue();
                    done.add(unit);
                    try (FileOutputStream o = new FileOutputStream(journal, true)) { o.write((unit + "\n").getBytes(StandardCharsets.UTF_8)); o.getFD().sync(); }
                }
            } finally { readerHandle = 0; PackReader.nativeClose(h); }
        }
        try (FileOutputStream o = new FileOutputStream(new File(data, GameSetup.MARK))) { o.write((BuildConfig.DM_PRODUCT + "\n").getBytes(StandardCharsets.UTF_8)); o.getFD().sync(); }
    }

    // ------------------------------------------------------------------ Python
    private static String field(String version, String key) {
        for (String line : version.split("\n")) if (line.startsWith(key + "=")) return line.substring(key.length() + 1).trim();
        throw new IllegalStateException("assets/py/VERSION has no " + key);
    }

    private File runSteps(File work, File exefs, File data) throws Exception {
        AssetManager assets = getAssets();
        File lib = new File(getApplicationInfo().nativeLibraryDir);
        File launcher = new File(lib, "libpylauncher.so"), deswizzle = new File(lib, "libdeswizzle.so");
        File xlate = new File(lib, "libdmsh_xlate.so"), workers = new File(lib, "libdmsh_shaders.so");
        for (File f : new File[]{launcher, deswizzle, xlate, workers}) if (!f.isFile()) throw new Fail("APK: " + f.getName() + " missing");
        String version;
        try (InputStream in = assets.open("py/VERSION")) { version = new String(in.readAllBytes(), StandardCharsets.UTF_8); }
        progress(Phase.STEPS, 0, t("Preparando las herramientas…", "Preparing the tools…"));
        File home = new File(getFilesDir(), "py/" + field(version, "runtime"));
        unpackOnce(assets, "py/runtime.zip", home);
        File tree = new File(work, "tree"), queries = new File(work, "queries"), stage = new File(work, "stage"), pywork = new File(work, "work"), tmp = new File(pywork, "tmp");
        unpackTree(assets, "py/tools.zip", tree, field(version, "tools"));
        unpackTree(assets, "py/queries.zip", queries, field(version, "queries"));
        for (File d : new File[]{stage, pywork, tmp}) if (!d.isDirectory() && !d.mkdirs()) throw new Fail("mkdir " + d.getName());

        // Qué pasos faltan (los ya terminados tienen su lista en stage/.units) | steps still to run
        List<String> todo = new ArrayList<>();
        for (String s : STEPS) if (!new File(stage, ".units/" + s + ".tsv").isFile()) todo.add(s);
        if (todo.isEmpty()) return stage;
        // Archivos que cuenta cada paso (pack_steps.tsv), para la barra | files each step counts, for the progress bar
        Map<String, Integer> expect = new HashMap<>();
        String tsv = GameSetup.read(new File(tree, "dm/tools/pack_steps.tsv"));
        if (tsv != null) for (String l : tsv.split("\n")) { String[] f = l.split("\t"); if (f.length == 4 && !l.startsWith("#")) expect.put(f[0], Integer.parseInt(f[1])); }
        Map<String, Integer> weight = Map.of("rewrite", 6, "art", 14, "overlay", 10, "shaders", 70);
        Map<String, Integer> got = new HashMap<>();
        for (String s : STEPS) if (!todo.contains(s)) got.put(s, expect.getOrDefault(s, 1));

        int cores = Math.max(1, Runtime.getRuntime().availableProcessors());
        String build;
        try {
            build = new JSONObject().put("dm", new File(tree, "dm").getPath()).put("exefs", exefs.getPath()).put("romfs", data.getParentFile().getPath())
                .put("stage", stage.getPath()).put("work", pywork.getPath()).put("python", launcher.getPath()).put("target", "android")
                .put("deswizzle", deswizzle.getPath()).put("qa_combat", false).put("xlate", xlate.getPath()).put("shader_lib", workers.getPath())
                .put("queries", queries.getPath()).put("monpic", JSONObject.NULL).put("tokens", cores)
                .put("shader_workers", Math.max(1, Math.min(4, cores - 1))).put("picture_threads", JSONObject.NULL).put("mode", "lanes").toString();
        } catch (JSONException e) { throw new IllegalStateException(e); }
        List<String> cmd = new ArrayList<>(List.of(launcher.getPath(), "-X", "utf8", new File(tree, "dm/tools/pack_steps.py").getPath(), "run", build));
        cmd.addAll(todo);
        File logs = new File(pywork, "build/pack_steps");
        if (!logs.isDirectory() && !logs.mkdirs()) throw new Fail("mkdir logs");
        ProcessBuilder pb = new ProcessBuilder(cmd).directory(pywork).redirectError(new File(logs, "runner.log"));
        Map<String, String> env = pb.environment();
        env.put("DM_PY_HOME", home.getPath()); env.put("LD_LIBRARY_PATH", lib.getPath()); env.put("TMPDIR", tmp.getPath()); env.put("HOME", pywork.getPath());
        Process p = pb.start();
        steps = p;
        String failure = null;
        try (BufferedReader out = new BufferedReader(new InputStreamReader(p.getInputStream(), StandardCharsets.UTF_8))) {
            for (String line; (line = out.readLine()) != null; ) {
                String[] f = line.split("\t", -1);
                if (f.length >= 3 && f[0].equals("file")) { try { got.put(f[1], Integer.parseInt(f[2])); } catch (NumberFormatException ignored) { } }
                else if (f.length >= 2 && f[0].equals("done")) got.put(f[1], expect.getOrDefault(f[1], 1));
                else if (f.length >= 3 && f[0].equals("error")) failure = f[1] + ": " + (f.length > 3 ? f[3] : f[2]);
                else continue;
                double pct = 0;
                for (String s : STEPS) pct += weight.get(s) * Math.min(1.0, got.getOrDefault(s, 0) / (double) Math.max(1, expect.getOrDefault(s, 1)));
                String what = f[1].equals("rewrite") ? t("Adaptando el programa del juego", "Adapting the game program")
                    : f[1].equals("art") ? t("Generando tablas y gráficos", "Generating tables and art")
                    : f[1].equals("overlay") ? t("Generando la interfaz táctil", "Generating the touch interface")
                    : t("Traduciendo sombreadores (lo más largo)", "Translating shaders (the longest part)");
                progress(Phase.STEPS, (int) Math.min(98, pct), what);
            }
        }
        int rc = p.waitFor();
        steps = null;
        if (cancel) throw new Fail("");
        if (rc != 0) {
            String tail = GameSetup.read(new File(logs, "runner.log"));
            if (tail != null && tail.length() > 600) tail = tail.substring(tail.length() - 600);
            throw new Fail(t("Falló un paso de la preparación", "A preparation step failed") + (failure == null ? "" : " (" + failure + ")") + (tail == null ? "" : "\n" + tail));
        }
        return stage;
    }

    private void install(File stage, File work) throws Exception {
        String product = GameSetup.read(new File(work, "tree/dm/PRODUCT"));
        product = product == null ? "" : product.split("\n")[0].trim();
        if (!product.equals(BuildConfig.DM_PRODUCT)) throw new Fail("PRODUCT " + product + " != " + BuildConfig.DM_PRODUCT);
        File rt = GameSetup.runtime(this), part = new File(getFilesDir(), "dm.part");
        GameSetup.deleteTree(part);
        if (!part.mkdirs()) throw new Fail("mkdir dm.part");
        for (String item : new String[]{"out", "shaders", "overlay", "derived.tsv"}) {
            File from = new File(stage, item);
            if (!from.exists()) throw new Fail(t("Falta ", "Missing ") + item);
            if (!from.renameTo(new File(part, item))) throw new Fail("move " + item);
        }
        File variants = new File(stage, "overlay_variants");
        if (variants.isDirectory() && !variants.renameTo(new File(part, "overlay_variants"))) throw new Fail("move overlay_variants");
        String info = "PRODUCT=" + product + "\nTARGET=android\nMADE=" + new SimpleDateFormat("yyyy-MM-dd'T'HH:mm:ss", Locale.ROOT).format(new Date()) + "\nBUILDER=phone\n";
        try (FileOutputStream o = new FileOutputStream(new File(part, "pack_info.txt"))) { o.write(info.getBytes(StandardCharsets.UTF_8)); o.getFD().sync(); }
        // Lo que tuviera el jugador (p. ej. un env de pruebas) se conserva | keep anything else the player had (e.g. a test env file)
        File[] old = rt.listFiles();
        if (old != null) for (File f : old) {
            String n = f.getName();
            if (n.equals("out") || n.equals("shaders") || n.equals("overlay") || n.equals("overlay_variants") || n.equals("derived.tsv") || n.equals("pack_info.txt")) continue;
            if (!f.renameTo(new File(part, n))) GameSetup.deleteTree(f);
        }
        GameSetup.deleteTree(rt);
        if (!part.renameTo(rt)) throw new Fail("move dm");
        GameSetup.deleteTree(work);
    }

    // ------------------------------------------------------------------ zips del APK | APK zips
    private static void unpackOnce(AssetManager assets, String zip, File home) throws IOException {
        File parent = home.getParentFile();
        if (!parent.isDirectory() && !parent.mkdirs()) throw new IOException("cannot create the runtime folder");
        File[] old = parent.listFiles();
        if (old != null) for (File f : old) if (!f.getName().equals(home.getName())) GameSetup.deleteTree(f);
        if (home.isDirectory()) return;
        File part = new File(parent, home.getName() + ".part");
        unzip(assets, zip, part);
        if (!part.renameTo(home)) throw new IOException("cannot move the runtime into place");
    }

    private static void unpackTree(AssetManager assets, String zip, File tree, String id) throws IOException {
        File marker = new File(tree.getParentFile(), tree.getName() + ".version");
        if (tree.isDirectory() && id.equals(GameSetup.read(marker))) return;
        if (marker.exists() && !marker.delete()) throw new IOException("cannot remove " + marker.getName());
        unzip(assets, zip, tree);
        try (FileOutputStream o = new FileOutputStream(marker)) { o.write(id.getBytes(StandardCharsets.UTF_8)); }
    }

    private static void unzip(AssetManager assets, String zip, File dir) throws IOException {
        GameSetup.deleteTree(dir);
        String root = dir.getCanonicalPath() + File.separator;
        byte[] buf = new byte[1 << 16];
        try (ZipInputStream z = new ZipInputStream(assets.open(zip))) {
            for (ZipEntry e; (e = z.getNextEntry()) != null; ) {
                File f = new File(dir, e.getName());
                if (!f.getCanonicalPath().startsWith(root)) throw new IOException("entry outside the folder in " + zip + ": " + e.getName());
                if (e.isDirectory()) { if (!f.isDirectory() && !f.mkdirs()) throw new IOException("cannot create " + e.getName()); continue; }
                File parent = f.getParentFile();
                if (!parent.isDirectory() && !parent.mkdirs()) throw new IOException("cannot create the folder of " + e.getName());
                try (FileOutputStream o = new FileOutputStream(f)) { for (int n; (n = z.read(buf)) > 0; ) o.write(buf, 0, n); }
            }
        }
    }
}
