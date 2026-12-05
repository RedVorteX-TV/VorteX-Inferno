// SPDX-License-Identifier: MIT
// Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
// VorteX Inferno — multijugador del launcher: lo que hace en C el launcher de Linux, desde libpackbuild (dm/android/vxnet_jni.c).
// Todas son bloqueantes: llamarlas desde un hilo propio. | Launcher multiplayer helpers (native, blocking: call from a worker thread).
package tv.redvortex.inferno;

final class NetTools {
    static { System.loadLibrary("packbuild"); }
    private NetTools() {}

    // Resultado de la comprobación | check result
    static final int OK = 0, NEEDS_PASS = 1, NO_ANSWER = -1, REFUSED = -2, BAD_CODE = -3;
    static final class Check { int code; String why; }

    // Comprueba con el anfitrión que se puede entrar (código, IPv4:puerto, [IPv6]:puerto o nombre:puerto) | pre-join check
    static Check check(String target, String pass) {
        Check c = new Check();
        try {
            String r = nativeCheck(target, pass, Lang.es());
            int t = r.indexOf('\t');
            c.code = Integer.parseInt(t < 0 ? r : r.substring(0, t)); c.why = t < 0 ? "" : r.substring(t + 1);
        } catch (Throwable e) { c.code = NO_ANSWER; c.why = ""; }
        return c;
    }

    // Abrir a Internet: resultado de abrir el puerto en el router | Internet: result of opening the router port
    static final class Open { boolean ok4, ok6, cgnat; String code4 = "", code6 = "", why = "", how = ""; }
    static Open open(int port) {
        Open o = new Open();
        try {
            String[] f = nativeOpen(port).split("\t", -1);
            if (f.length >= 8) { o.ok4 = f[0].equals("1"); o.code4 = f[1]; o.ok6 = f[2].equals("1"); o.code6 = f[3]; o.cgnat = f[4].equals("1");
                                 o.why = Lang.es() ? f[5] : f[6]; o.how = f[7]; }
        } catch (Throwable ignored) { }
        return o;
    }
    static void close(int port) { try { nativeClose(port); } catch (Throwable ignored) { } }
    static boolean hasOnline() { try { return nativeHasOnline(); } catch (Throwable e) { return false; } }

    private static native String nativeCheck(String target, String pass, boolean es);
    private static native String nativeOpen(int port);
    private static native void nativeClose(int port);
    private static native boolean nativeHasOnline();
}
