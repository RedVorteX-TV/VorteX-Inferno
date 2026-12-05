// SPDX-License-Identifier: MIT
// Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
// VorteX Inferno — idioma del launcher y de «Preparar el juego»: el del sistema (o el que se elija para la app en los ajustes de
// Android 13+). El español va en el código, junto al inglés, con t("español", "English"); los demás idiomas salen de la tabla
// dm/android/i18n/launcher_text.tsv (la copia gen_strings.py a res/raw), buscando por el texto en inglés. Lo que falte sale en inglés.
// Catalán, gallego y euskera usan el español. Los textos con datos usan tf() con %s y la tabla guarda la plantilla.
// Launcher / setup language follows the system (or Android 13+ per-app language). Spanish and English live in the code; the other
// languages come from launcher_text.tsv, keyed by the English text; anything missing falls back to English.
package tv.redvortex.inferno;

import android.content.Context;
import java.io.BufferedReader;
import java.io.InputStreamReader;
import java.nio.charset.StandardCharsets;
import java.util.HashMap;
import java.util.Locale;
import java.util.Map;

final class Lang {
    private Lang() {}

    private static volatile Map<String, String> table;   // inglés → traducción al idioma actual | English → current language
    private static volatile String loadedFor;

    // Idioma a usar: es, en, o una columna de la tabla | language to use: es, en or a table column
    static String code() {
        String g = Locale.getDefault().getLanguage();
        switch (g) {
            case "es": case "ca": case "gl": case "eu": return "es";
            case "pt": case "fr": case "de": case "it": case "ru": case "pl": case "ko": case "ja": case "zh": return g;
            default: return "en";
        }
    }

    static boolean es() { return code().equals("es"); }

    // Carga la columna del idioma actual (una vez; otra vez si el idioma cambia) | load the current language column
    static void init(Context c) {
        String want = code();
        if (want.equals(loadedFor)) return;
        Map<String, String> m = new HashMap<>();
        if (!want.equals("es") && !want.equals("en")) {
            try (BufferedReader r = new BufferedReader(new InputStreamReader(
                    c.getApplicationContext().getResources().openRawResource(R.raw.launcher_text), StandardCharsets.UTF_8))) {
                String first; do { first = r.readLine(); } while (first != null && first.startsWith("#"));
                if (first == null) throw new java.io.IOException("empty");
                String[] head = first.split("\t", -1);
                int col = -1;
                for (int i = 1; i < head.length; i++) if (head[i].equals(want)) col = i;
                String line;
                while (col > 0 && (line = r.readLine()) != null) {
                    if (line.isEmpty() || line.startsWith("#")) continue;
                    String[] f = line.split("\t", -1);
                    if (f.length > col && !f[col].isEmpty()) m.put(unescape(f[0]), unescape(f[col]));
                }
            } catch (Exception e) { android.util.Log.w("vxi", "lang " + want, e); }
        }
        table = m; loadedFor = want;
    }

    private static String unescape(String s) { return s.replace("\\n", "\n").replace("\\t", "\t"); }

    static String t(String spanish, String english) {
        String c = code();
        if (c.equals("es")) return spanish;
        Map<String, String> m = table;
        if (c.equals("en") || m == null || !c.equals(loadedFor)) return english;
        String v = m.get(english);
        return v != null ? v : english;
    }

    // Con datos: plantillas con %s (o %d) | with data: %s templates
    static String tf(String spanish, String english, Object... args) { return String.format(Locale.ROOT, t(spanish, english), args); }
}
