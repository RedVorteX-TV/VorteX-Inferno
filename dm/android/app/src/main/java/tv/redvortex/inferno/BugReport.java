// SPDX-License-Identifier: MIT
// Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
// VorteX Inferno — «Informar de un fallo en GitHub» desde el launcher.
// 1) Guarda el diagnóstico completo (ShareLog: esta vez y la anterior, también tras un cierre) en Download/VorteX Inferno/diagnostico/
//    con MediaStore (sin permisos), para poder adjuntarlo en GitHub desde el selector de archivos.
// 2) Abre en el navegador una incidencia nueva del repositorio con título y texto ya rellenos: versión, aparato, Android y, del registro,
//    el cierre (si lo hubo) y las últimas líneas. El jugador solo tiene que adjuntar el archivo y enviarla con su cuenta de GitHub.
//    No se manda nada sin que el jugador lo vea y lo envíe; la app no usa ninguna cuenta ni clave.
// "Report a bug on GitHub": saves the full diagnostics to Download/VorteX Inferno/diagnostico/ (MediaStore, no permission) and opens a
// prefilled new-issue page; the player attaches the file and submits it with their own GitHub account. Nothing is sent automatically.
package tv.redvortex.inferno;

import android.app.Activity;
import android.content.ContentValues;
import android.content.Intent;
import android.net.Uri;
import android.os.Build;
import android.os.Environment;
import android.provider.MediaStore;
import android.widget.Toast;
import java.io.File;
import java.io.FileInputStream;
import java.io.InputStream;
import java.io.OutputStream;
import java.io.RandomAccessFile;
import java.net.URLEncoder;
import java.nio.charset.StandardCharsets;
import java.text.SimpleDateFormat;
import java.util.ArrayList;
import java.util.Date;
import java.util.List;
import java.util.Locale;

final class BugReport {
    private BugReport() {}
    private static volatile boolean busy;
    static final String FOLDER = Environment.DIRECTORY_DOWNLOADS + "/VorteX Inferno/diagnostico";

    static void start(Activity a, File bootLog) {
        if (busy) return;
        busy = true;
        Toast.makeText(a, Lang.t("Preparando el informe…", "Preparing the report…"), Toast.LENGTH_SHORT).show();
        new Thread(() -> {
            String version = "?"; long code = 0;
            try { android.content.pm.PackageInfo pi = a.getPackageManager().getPackageInfo(a.getPackageName(), 0); version = pi.versionName; code = pi.getLongVersionCode(); }
            catch (Exception ignored) { }
            String stamp = new SimpleDateFormat("yyyyMMdd_HHmmss", Locale.US).format(new Date());
            String name = "VorteX-Inferno_diagnostico_" + version + "_" + stamp + ".txt";
            String saved = null; String excerpt = "";
            try {
                File tmp = ShareLog.write(bootLog, a.getCacheDir(), name, DmActivity.shareLogHeader(a, version, code));
                saved = toDownloads(a, tmp, name) ? FOLDER + "/" + name : null;
                excerpt = excerpt(bootLog);
                tmp.delete();
            } catch (Exception e) { android.util.Log.w("vxi", "bug report", e); }
            String title = Lang.t("Fallo: ", "Bug: ") + Lang.t("(describe qué pasó)", "(describe what happened)");
            StringBuilder body = new StringBuilder();
            body.append("**").append(Lang.t("Qué pasó", "What happened")).append(":**\n")
                .append(Lang.t("(Cuéntalo aquí: qué hacías y qué esperabas.)", "(Tell us here: what you were doing and what you expected.)")).append("\n\n");
            body.append("**").append(Lang.t("Diagnóstico", "Diagnostics")).append(":** ");
            body.append(saved != null
                ? Lang.tf("adjunta el archivo %s (arrástralo aquí o pulsa «Paste, drop, or click to add files»).",
                          "attach the file %s (drag it here or tap \"Paste, drop, or click to add files\").", saved)
                : Lang.t("no se pudo guardar el archivo; usa «Compartir diagnóstico» en el launcher.",
                         "the file could not be saved; use \"Share diagnostics\" in the launcher."));
            body.append("\n\n**").append(Lang.t("Equipo", "System")).append(":** VorteX Inferno ").append(version).append(" (").append(code).append("), ")
                .append(Build.MANUFACTURER).append(' ').append(Build.MODEL).append(", Android ").append(Build.VERSION.RELEASE)
                .append(" (SDK ").append(Build.VERSION.SDK_INT).append("), ").append(Build.SOC_MANUFACTURER).append(' ').append(Build.SOC_MODEL).append("\n\n");
            // GitHub no acepta direcciones muy largas: se recorta el extracto (por el principio) hasta que quepa | keep the URL under ~7.5 KB
            String base = "https://github.com/" + UpdateCheck.REPO + "/issues/new?title=" + enc(title) + "&body=", url;
            while (true) {
                String b = body + (excerpt.isEmpty() ? "" : "<details><summary>" + Lang.t("Final del registro", "End of the log") + "</summary>\n\n```\n" + excerpt + "\n```\n</details>\n");
                url = base + enc(b);
                if (url.length() <= 7500 || excerpt.isEmpty()) break;
                int cut = excerpt.indexOf('\n', excerpt.length() / 4);
                excerpt = cut < 0 ? "" : excerpt.substring(cut + 1);
            }
            String where = saved, go = url;
            a.runOnUiThread(() -> {
                busy = false;
                if (where != null) Toast.makeText(a, Lang.tf("Guardado en %s. Adjúntalo en GitHub.", "Saved to %s. Attach it on GitHub.", where), Toast.LENGTH_LONG).show();
                try { a.startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(go))); }
                catch (Exception e) { Toast.makeText(a, Lang.t("No hay navegador para abrir GitHub.", "No browser to open GitHub."), Toast.LENGTH_LONG).show(); }
            });
        }, "vxi-bugreport").start();
    }

    private static String enc(String s) {
        try { return URLEncoder.encode(s, "UTF-8").replace("+", "%20"); } catch (Exception e) { return ""; }
    }

    // Copia el diagnóstico a Descargas/VorteX Inferno/diagnostico con MediaStore | copy into Downloads via MediaStore
    private static boolean toDownloads(Activity a, File src, String name) {
        ContentValues v = new ContentValues();
        v.put(MediaStore.MediaColumns.DISPLAY_NAME, name);
        v.put(MediaStore.MediaColumns.MIME_TYPE, "text/plain");
        v.put(MediaStore.MediaColumns.RELATIVE_PATH, FOLDER);
        v.put(MediaStore.MediaColumns.IS_PENDING, 1);
        Uri u = a.getContentResolver().insert(MediaStore.Downloads.EXTERNAL_CONTENT_URI, v);
        if (u == null) return false;
        try (InputStream in = new FileInputStream(src); OutputStream out = a.getContentResolver().openOutputStream(u)) {
            byte[] buf = new byte[1 << 16]; int n; while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
        } catch (Exception e) { a.getContentResolver().delete(u, null, null); return false; }
        v.clear(); v.put(MediaStore.MediaColumns.IS_PENDING, 0);
        a.getContentResolver().update(u, v, null, null);
        return true;
    }

    // Del final del registro: el cierre (si lo hubo) y las últimas líneas, sin las de rendimiento; lo justo para que la URL no sea enorme
    // From the end of the log: the crash (if any) and the last lines without perf noise, kept short for the URL
    static String excerpt(File log) {
        try (RandomAccessFile f = new RandomAccessFile(log, "r")) {
            long len = f.length(), from = Math.max(0, len - (256 << 10));
            byte[] b = new byte[(int) (len - from)]; f.seek(from); f.readFully(b);
            String[] lines = new String(b, StandardCharsets.UTF_8).split("\n");
            int start = 0;
            for (int i = lines.length - 1; i >= 0; i--) if (lines[i].contains(ShareLog.KEYS[0])) { start = i; break; }   // última partida | last run
            List<String> keep = new ArrayList<>();
            int crash = -1;
            for (int i = start; i < lines.length; i++) if (lines[i].contains("CRASH")) { crash = i; break; }
            int end = crash >= 0 ? Math.min(lines.length, crash + 12) : lines.length;
            for (int i = Math.max(start, end - 200); i < end; i++) {
                String s = lines[i];
                if (s.startsWith("NVN PERF") || s.startsWith("NVN shader") || s.contains("[perf]")) continue;
                keep.add(s.length() > 300 ? s.substring(0, 300) + "…" : s);
            }
            StringBuilder sb = new StringBuilder();
            for (int i = Math.max(0, keep.size() - 45); i < keep.size(); i++) sb.append(keep.get(i)).append('\n');
            String r = sb.toString().trim();
            return r.length() > 3500 ? r.substring(r.length() - 3500) : r;
        } catch (Exception e) { return ""; }
    }
}
