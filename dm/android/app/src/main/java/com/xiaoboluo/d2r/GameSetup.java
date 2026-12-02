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
    static File dataRoot(Context c) { File e = c.getExternalFilesDir(null); return e == null ? null : e; }
    static File data(Context c) { File r = dataRoot(c); return r == null ? null : new File(r, "data"); }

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
