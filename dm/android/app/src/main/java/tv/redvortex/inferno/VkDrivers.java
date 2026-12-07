// SPDX-License-Identifier: MIT
// Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
// VorteX Inferno — drivers gráficos (Vulkan) propios para GPU Adreno y Mali, en el formato de AdrenoTools (el mismo que usan Eden, Yuzu-forks,
// Winlator…): un .zip con meta.json (name, description, driverVersion, libraryName…) y la biblioteca del driver (p. ej. Mesa Turnip).
// Se descomprime en files/vk_drivers/<carpeta>/ y el juego lo carga con libadrenotools (dm/android/vk_driver.c).
// En las Mali el APK trae Mesa PanVK (assets/vk_builtin/panvk, lo pone tools/fetch_panvk.py al compilar): se copia a files/vk_drivers/
// panvk-integrado/ y es el driver por defecto mientras el usuario no elija otro; si con él el juego se cierra al arrancar dos veces seguidas,
// el launcher vuelve solo al del sistema (LauncherActivity.checkDriverProbe).
// Custom Vulkan drivers for Adreno and Mali GPUs in the AdrenoTools package format; unpacked into files/vk_drivers/<dir>/ and loaded by
// vk_driver.c. On Mali the APK ships Mesa PanVK, copied to files/vk_drivers/panvk-integrado/ and used by default until the user picks another.
package tv.redvortex.inferno;

import android.content.Context;
import android.net.Uri;
import android.os.Build;

import org.json.JSONObject;

import java.io.ByteArrayOutputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.zip.ZipEntry;
import java.util.zip.ZipInputStream;

final class VkDrivers {
    private VkDrivers() { }

    static final class Driver {
        final String dir, name, version, lib, description;
        Driver(String dir, String name, String version, String lib, String description) { this.dir = dir; this.name = name; this.version = version; this.lib = lib; this.description = description; }
        String title() { return version.isEmpty() || name.contains(version) ? name : name + " (" + version + ")"; }
    }

    static File root(Context c) { return new File(c.getFilesDir(), "vk_drivers"); }

    static final String BUILTIN = "panvk-integrado";   // carpeta del driver integrado | bundled driver folder
    static final String ASSET = "vk_builtin/panvk";

    // Drivers propios: GPU Adreno (Turnip…) o Mali sobre mali_kbase (PanVK) | custom drivers: Adreno or Mali (kbase) GPUs
    static boolean supported() { return adreno() || mali(); }
    static boolean mali() { return new File("/dev/mali0").exists(); }
    static boolean adreno() {
        if (Build.VERSION.SDK_INT >= 31) {
            String m = Build.SOC_MANUFACTURER == null ? "" : Build.SOC_MANUFACTURER.toLowerCase();
            if (m.contains("qti") || m.contains("qualcomm")) return true;
        }
        if (new File("/dev/kgsl-3d0").exists()) return true;
        String hw = (Build.HARDWARE + " " + Build.BOARD).toLowerCase();
        return hw.contains("qcom");
    }

    static Driver read(File d) {
        try {
            JSONObject j = new JSONObject(new String(readAll(new java.io.FileInputStream(new File(d, "meta.json"))), "UTF-8"));
            String lib = j.optString("libraryName", "");
            if (lib.isEmpty() || !new File(d, lib).isFile()) return null;
            return new Driver(d.getName(), j.optString("name", d.getName()), j.optString("driverVersion", ""), lib, j.optString("description", ""));
        } catch (Exception e) { return null; }
    }

    static List<Driver> list(Context c) {
        ArrayList<Driver> r = new ArrayList<>();
        File[] ds = root(c).listFiles();
        if (ds != null) for (File d : ds) { Driver v = d.isDirectory() ? read(d) : null; if (v != null) r.add(v); }
        Collections.sort(r, (a, b) -> a.title().compareToIgnoreCase(b.title()));
        return r;
    }

    static Driver find(Context c, String dir) {
        if (dir == null || dir.isEmpty() || dir.contains("/") || dir.startsWith(".")) return null;
        File d = new File(root(c), dir);
        return d.isDirectory() ? read(d) : null;
    }

    // Variables para el juego (vacío = driver del sistema) | environment for the game (empty = system driver)
    static List<String> env(Context c, String dir) {
        ArrayList<String> e = new ArrayList<>();
        Driver d = supported() ? find(c, dir) : null;
        if (d == null) return e;
        e.add("DM_VK_DRIVER_DIR=" + new File(root(c), d.dir).getAbsolutePath() + "/");
        e.add("DM_VK_DRIVER_LIB=" + d.lib);
        e.add("DM_NATIVE_LIB_DIR=" + c.getApplicationInfo().nativeLibraryDir);
        return e;
    }

    // Instala el .zip elegido; devuelve el driver o lanza IOException con el motivo | installs the picked zip
    static Driver install(Context c, Uri uri) throws IOException {
        File base = root(c); if (!base.isDirectory() && !base.mkdirs()) throw new IOException("mkdir " + base);
        File tmp = new File(base, ".install"); deleteTree(tmp);
        if (!tmp.mkdirs()) throw new IOException("mkdir " + tmp);
        String canon = tmp.getCanonicalPath() + File.separator;
        long total = 0; int files = 0;
        try (InputStream in = c.getContentResolver().openInputStream(uri)) {
            if (in == null) throw new IOException("open");
            ZipInputStream z = new ZipInputStream(in);
            byte[] buf = new byte[1 << 16];
            for (ZipEntry e; (e = z.getNextEntry()) != null; ) {
                String n = e.getName();
                // Sin rutas que se salgan de la carpeta | no paths escaping the folder
                File out = new File(tmp, n);
                if (!out.getCanonicalPath().startsWith(canon)) throw new IOException("bad entry " + n);
                if (e.isDirectory()) { out.mkdirs(); continue; }
                if (++files > 64) throw new IOException("too many files");
                File p = out.getParentFile(); if (p != null) p.mkdirs();
                try (OutputStream o = new FileOutputStream(out)) {
                    for (int k; (k = z.read(buf)) > 0; ) { total += k; if (total > (256L << 20)) throw new IOException("too big"); o.write(buf, 0, k); }
                }
            }
        } catch (IOException ex) { deleteTree(tmp); throw ex; }
        // meta.json en la raíz o en una sola subcarpeta | meta.json at the root or inside a single subfolder
        File src = tmp;
        if (!new File(src, "meta.json").isFile()) {
            File[] in = tmp.listFiles();
            if (in != null && in.length == 1 && in[0].isDirectory() && new File(in[0], "meta.json").isFile()) src = in[0];
        }
        Driver d = read(src);
        if (d == null) { deleteTree(tmp); throw new IOException("meta.json"); }
        String id = slug(d.title()); File dst = new File(base, id);
        for (int k = 2; dst.exists(); k++) dst = new File(base, id + "-" + k);
        if (!src.renameTo(dst)) { deleteTree(tmp); throw new IOException("rename"); }
        deleteTree(tmp);
        Driver r = read(dst);
        if (r == null) { deleteTree(dst); throw new IOException("meta.json"); }
        return r;
    }

    static void remove(Context c, String dir) { if (!BUILTIN.equals(dir) && find(c, dir) != null) deleteTree(new File(root(c), dir)); }

    static boolean isBuiltin(Driver d) { return d != null && BUILTIN.equals(d.dir); }

    // Copia (o actualiza) el driver integrado desde el APK; solo en GPU Mali. Devuelve si está listo. Se llama en segundo plano.
    // Copies (or updates) the bundled driver out of the APK; Mali only. Returns whether it is ready. Runs in the background.
    static boolean ensureBuiltin(Context c) {
        if (!mali()) return false;
        File dst = new File(root(c), BUILTIN);
        try {
            String meta;
            try { meta = new String(readAll(c.getAssets().open(ASSET + "/meta.json")), "UTF-8"); } catch (IOException e) { return false; }   // APK sin él | APK without it
            File have = new File(dst, "meta.json");
            if (have.isFile() && meta.equals(new String(readAll(new java.io.FileInputStream(have)), "UTF-8")) && read(dst) != null) return true;
            String lib = new JSONObject(meta).getString("libraryName");
            File tmp = new File(root(c), ".builtin"); deleteTree(tmp);
            if (!tmp.mkdirs()) throw new IOException("mkdir " + tmp);
            try (InputStream in = c.getAssets().open(ASSET + "/" + lib); OutputStream o = new FileOutputStream(new File(tmp, lib))) {
                byte[] b = new byte[1 << 16]; for (int k; (k = in.read(b)) > 0; ) o.write(b, 0, k);
            }
            try (OutputStream o = new FileOutputStream(new File(tmp, "meta.json"))) { o.write(meta.getBytes("UTF-8")); }
            deleteTree(dst);
            if (!tmp.renameTo(dst)) throw new IOException("rename");
            return read(dst) != null;
        } catch (Exception e) { android.util.Log.e("dm", "driver integrado | bundled driver: " + e); return false; }
    }

    private static String slug(String s) {
        StringBuilder b = new StringBuilder();
        for (char ch : s.toCharArray()) { if (Character.isLetterOrDigit(ch) && ch < 128) b.append(Character.toLowerCase(ch)); else if (b.length() > 0 && b.charAt(b.length() - 1) != '-') b.append('-'); }
        String r = b.toString().replaceAll("^-+|-+$", "");
        if (r.length() > 40) r = r.substring(0, 40);
        return r.isEmpty() ? "driver" : r;
    }

    private static byte[] readAll(InputStream in) throws IOException {
        try (InputStream i = in) { ByteArrayOutputStream o = new ByteArrayOutputStream(); byte[] b = new byte[8192]; for (int k; (k = i.read(b)) > 0; ) { o.write(b, 0, k); if (o.size() > (1 << 20)) throw new IOException("meta.json too big"); } return o.toByteArray(); }
    }

    static void deleteTree(File f) {
        if (f == null || !f.exists()) return;
        File[] in = f.isDirectory() ? f.listFiles() : null;
        if (in != null) for (File k : in) deleteTree(k);
        f.delete();
    }
}
