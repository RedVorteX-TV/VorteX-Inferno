// SPDX-License-Identifier: MIT
// Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
package tv.redvortex.inferno;

// Comprobación de actualizaciones: mira la última release de GitHub de VorteX Inferno (como mucho una vez cada 6 horas, en segundo plano)
// y, si su etiqueta es una versión mayor que DM_VORTEX_VERSION (dm/host/dm_vortex_version.h), el launcher lo avisa con un botón que abre
// la descarga del .apk de esa release (o su página). No descarga ni instala nada por su cuenta y no envía ningún dato: es una petición
// pública a la API de GitHub. Convención de etiquetas: «v» + DM_VORTEX_VERSION, p. ej. v1.1.0 (la misma que usa el launcher de Linux).
// Update check: looks at VorteX Inferno's latest GitHub release (at most every 6 hours, in the background); if its tag is a higher version than
// DM_VORTEX_VERSION, the launcher shows a button that opens that release's .apk download (or its page). It downloads and installs nothing by
// itself and sends no data. Tag convention: "v" + DM_VORTEX_VERSION, e.g. v1.1.0 (the same as the Linux launcher).

import android.content.Context;
import android.content.SharedPreferences;
import java.io.InputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;
import org.json.JSONArray;
import org.json.JSONObject;

final class UpdateCheck {
    static final String REPO = "RedVorteX-TV/VorteX-Inferno";
    private static final String API = "https://api.github.com/repos/" + REPO + "/releases/latest";
    private static final long EVERY_MS = 6 * 3600 * 1000L;

    // Lo que se encontró: versión nueva y adónde llevar al jugador | what was found: new version and where to send the player
    static final class Found { final String version, url, notes; Found(String v, String u, String n) { version = v; url = u; notes = n; } }

    interface Listener { void found(Found f); }

    private UpdateCheck() {}

    // Devuelve lo guardado de la última comprobación (si sigue siendo más nuevo) y, si toca, comprueba otra vez en segundo plano
    // Returns the saved result of the last check (if still newer) and, when due, checks again in the background
    static Found cached(Context c) {
        SharedPreferences p = c.getSharedPreferences("update", Context.MODE_PRIVATE);
        String v = p.getString("version", null), u = p.getString("url", null);
        return v != null && u != null && newer(v, BuildConfig.DM_VORTEX_VERSION) ? new Found(v, u, p.getString("notes", "")) : null;
    }

    static void check(Context c, Listener l) {
        SharedPreferences p = c.getSharedPreferences("update", Context.MODE_PRIVATE);
        if (System.currentTimeMillis() - p.getLong("checked", 0) < EVERY_MS) return;
        Context app = c.getApplicationContext();
        new Thread(() -> {
            try {
                HttpURLConnection h = (HttpURLConnection) new URL(API).openConnection();
                h.setConnectTimeout(8000); h.setReadTimeout(8000);
                h.setRequestProperty("Accept", "application/vnd.github+json");
                h.setRequestProperty("User-Agent", "VorteX-Inferno-Android/" + BuildConfig.DM_VORTEX_VERSION);
                int code = h.getResponseCode();
                // 404: no hay releases todavía (o el repositorio no es público): no es un error para el jugador | no releases yet, or the repo is not public
                if (code != 200) { p.edit().putLong("checked", System.currentTimeMillis()).apply(); return; }
                String body;
                try (InputStream in = h.getInputStream()) { body = new String(in.readNBytes(1 << 20), StandardCharsets.UTF_8); }
                JSONObject r = new JSONObject(body);
                if (r.optBoolean("draft") || r.optBoolean("prerelease")) return;
                String tag = r.optString("tag_name", ""), version = tag.startsWith("v") || tag.startsWith("V") ? tag.substring(1) : tag;
                String url = r.optString("html_url", "https://github.com/" + REPO + "/releases");
                JSONArray assets = r.optJSONArray("assets");
                if (assets != null) for (int i = 0; i < assets.length(); i++) {
                    JSONObject a = assets.getJSONObject(i);
                    if (a.optString("name", "").toLowerCase(java.util.Locale.ROOT).endsWith(".apk")) { url = a.optString("browser_download_url", url); break; }
                }
                String notes = r.optString("name", "");
                p.edit().putLong("checked", System.currentTimeMillis()).putString("version", version).putString("url", url).putString("notes", notes).apply();
                if (newer(version, BuildConfig.DM_VORTEX_VERSION) && l != null) l.found(new Found(version, url, notes));
            } catch (Exception ignored) {
                // sin red o respuesta rara: se reintenta en la próxima apertura | no network or odd reply: retried next time
            }
        }, "vxi-update").start();
    }

    // ¿a es una versión mayor que b? (números separados por puntos; lo que no es número se ignora) | is a a higher version than b?
    static boolean newer(String a, String b) {
        int[] x = parts(a), y = parts(b);
        for (int i = 0; i < Math.max(x.length, y.length); i++) {
            int p = i < x.length ? x[i] : 0, q = i < y.length ? y[i] : 0;
            if (p != q) return p > q;
        }
        return false;
    }

    private static int[] parts(String v) {
        String[] s = v.split("[.\\-+]");
        int[] out = new int[s.length]; int n = 0;
        for (String t : s) { try { out[n++] = Integer.parseInt(t.replaceAll("[^0-9]", "")); } catch (NumberFormatException e) { break; } }
        return java.util.Arrays.copyOf(out, n);
    }
}
