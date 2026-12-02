package com.xiaoboluo.d2r;

// Dónde deja el juego preparado el constructor del teléfono y cómo se sabe si ya está listo.
//   files/dm/             el paquete (out/ shaders/ overlay/ overlay_variants/ derived.tsv pack_info.txt), lo mismo que el paquete importado
//   <externo privado>/data/  los archivos .data del juego extraídos de tus .nsp (+ .build.config); .d2rv-setup marca que están completos
//   files/setup/          trabajo del constructor (exefs, árbol de herramientas, etapas); se borra al terminar
// Where the phone builder leaves the prepared game and how to tell whether it is ready: files/dm/ holds the pack (same as an imported one),
// the external private data/ folder holds the game archives extracted from your .nsp files, files/setup/ is the builder's work folder.

import android.content.Context;
import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;

final class GameSetup {
    static final String MARK = ".d2rv-setup";

    private GameSetup() {}

    static File runtime(Context c) { return new File(c.getFilesDir(), "dm"); }
    static File work(Context c) { return new File(c.getFilesDir(), "setup"); }
    // Dónde van los datos del juego (~9 GB): lo elige el jugador en «Preparar el juego» (SetupActivity). Por defecto la carpeta privada de la
    // app en la memoria interna; también la de la tarjeta SD, o una carpeta cualquiera («<carpeta>/D2R Vortex», necesita el permiso de todos
    // los archivos). El paquete (files/dm, ~0,7 GB) y el ExeFS van siempre en la memoria interna.
    // Where the game data (~9 GB) goes: chosen by the player in SetupActivity. Default: the app's private folder on internal storage; also the
    // SD card's, or any folder ("<folder>/D2R Vortex", needs all-files access). The pack and ExeFS always stay on internal storage.
    static final String ROOT = "root";
    static File dataRoot(Context c) {
        String r = c.getSharedPreferences(SetupService.PREFS, Context.MODE_PRIVATE).getString(ROOT, null);
        if (r != null) return new File(r);
        File e = c.getExternalFilesDir(null);
        return e == null ? null : e;
    }
    static File data(Context c) { File r = dataRoot(c); return r == null ? null : new File(r, "data"); }

    // ¿Es una carpeta privada de la app (no necesita permisos y se borra al desinstalar la app)? | an app-private folder?
    static boolean privateRoot(Context c, File root) {
        if (root == null) return true;
        for (File f : c.getExternalFilesDirs(null)) if (f != null && f.getAbsolutePath().equals(root.getAbsolutePath())) return true;
        return false;
    }

    // Borra el juego preparado (paquete, ExeFS, datos extraídos, herramientas). Las partidas (files/save) solo si se pide.
    // Removes the prepared game (pack, ExeFS, extracted data, tools). Saves (files/save) only when asked.
    static void uninstall(Context c, boolean saves) throws IOException {
        File root = dataRoot(c);
        deleteTree(new File(c.getFilesDir(), "dm"));
        deleteTree(new File(c.getFilesDir(), "dm.part"));
        deleteTree(new File(c.getFilesDir(), "exefs"));
        deleteTree(new File(c.getFilesDir(), "setup"));
        deleteTree(new File(c.getFilesDir(), "py"));
        deleteTree(new File(c.getFilesDir(), "romfs"));
        deleteTree(new File(c.getFilesDir(), "temp"));
        if (root != null) {
            deleteTree(new File(root, "data"));
            File[] left = root.listFiles();
            if (!privateRoot(c, root) && left != null && left.length == 0) root.delete();   // «<carpeta>/D2R Vortex» vacía | empty folder we made
        }
        File ext = c.getExternalFilesDir(null);
        if (ext != null) deleteTree(new File(ext, "dm"));
        if (saves) deleteTree(new File(c.getFilesDir(), "save"));
        android.content.SharedPreferences sp = c.getSharedPreferences(SetupService.PREFS, Context.MODE_PRIVATE);
        for (String k : new String[]{SetupService.BASE, SetupService.UPDATE, SetupService.DLC, SetupService.KEYS}) {
            String u = sp.getString(k, null);
            if (u != null) { try { c.getContentResolver().releasePersistableUriPermission(android.net.Uri.parse(u), android.content.Intent.FLAG_GRANT_READ_URI_PERMISSION); } catch (Exception ignored) { } }
        }
        sp.edit().clear().apply();
    }

    static String gb(long bytes) { return String.format(java.util.Locale.ROOT, "%.1f GB", bytes / 1e9); }

    static String read(File f) {
        try { return new String(Files.readAllBytes(f.toPath()), StandardCharsets.UTF_8); } catch (IOException e) { return null; }
    }

    static String product(String info) {
        if (info != null) for (String line : info.split("\n")) if (line.startsWith("PRODUCT=")) return line.substring(8).trim();
        return null;
    }

    // El paquete de esta versión está en files/dm | this version's pack is in files/dm
    static boolean packReady(Context c) {
        File rt = runtime(c);
        return new File(rt, "out/main.patched.bin").isFile() && BuildConfig.DM_PRODUCT.equals(product(read(new File(rt, "pack_info.txt"))));
    }

    // Los archivos del juego extraídos por el constructor están completos | the builder's extracted game files are complete
    static boolean dataReady(Context c) {
        File d = data(c);
        return d != null && new File(d, MARK).isFile();
    }

    // Preparado por el constructor del teléfono: no hace falta ningún permiso de almacenamiento | prepared by the phone builder: no storage permission needed
    static boolean ready(Context c) { return packReady(c) && dataReady(c); }

    static void deleteTree(File f) throws IOException {
        if (f == null || !f.exists() && !Files.isSymbolicLink(f.toPath())) return;
        File[] kids = f.isDirectory() && !Files.isSymbolicLink(f.toPath()) ? f.listFiles() : null;
        if (kids != null) for (File k : kids) deleteTree(k);
        if (!f.delete()) throw new IOException("cannot remove " + f.getName());
    }
}
