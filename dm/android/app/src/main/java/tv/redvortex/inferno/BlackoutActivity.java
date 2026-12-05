// SPDX-License-Identifier: MIT
// Copyright (c) 2026 RedVorteX-TV (VorteX Inferno) — https://youtube.com/@redvortex-tv
// VorteX Inferno — «Apagar las pantallas» mientras se prepara el juego.
// Pone en negro la pantalla (y la segunda pantalla si la hay, como en la AYN Thor) con el brillo al mínimo, sin dejar que el
// sistema la apague de verdad: así sigue recibiendo toques y botones del mando. Cualquier toque, botón o movimiento claro de un
// stick vuelve a encenderlas todas, y también se encienden solas cuando la preparación termina.
// La preparación no se para: la hace SetupService (servicio en primer plano con su WakeLock).
// "Turn the screens off" during game setup: black window(s) at minimum brightness on every display; any touch, button or clear
// stick movement wakes them all, and they wake on their own when setup ends. Setup keeps running in SetupService.
package tv.redvortex.inferno;

import android.app.Activity;
import android.app.ActivityOptions;
import android.content.Context;
import android.content.Intent;
import android.graphics.Color;
import android.hardware.display.DisplayManager;
import android.os.Bundle;
import android.os.Handler;
import android.os.Looper;
import android.view.Display;
import android.view.InputDevice;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.View;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.WindowManager;
import android.widget.Toast;
import java.util.ArrayList;
import java.util.List;

public class BlackoutActivity extends Activity {
    private static final List<BlackoutActivity> live = new ArrayList<>();
    private static boolean waking;
    private final Handler ui = new Handler(Looper.getMainLooper());
    private long shownAt;

    // Cuántas pantallas tiene el aparato (para el texto del botón) | how many displays (for the button label)
    static int displayCount(Context c) {
        DisplayManager dm = c.getSystemService(DisplayManager.class);
        return dm == null ? 1 : Math.max(1, dm.getDisplays().length);
    }

    // Abre una ventana negra en la pantalla actual y otra en cada una de las demás | one black window on this display and on each other
    static void start(Activity from) {
        waking = false;
        int here = from.getDisplay() != null ? from.getDisplay().getDisplayId() : Display.DEFAULT_DISPLAY;
        from.startActivity(new Intent(from, BlackoutActivity.class));
        DisplayManager dm = from.getSystemService(DisplayManager.class);
        if (dm == null) return;
        for (Display d : dm.getDisplays()) {
            if (d.getDisplayId() == here || d.getState() == Display.STATE_OFF) continue;
            try {
                ActivityOptions o = ActivityOptions.makeBasic().setLaunchDisplayId(d.getDisplayId());
                from.startActivity(new Intent(from, BlackoutActivity.class)
                        .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_MULTIPLE_TASK), o.toBundle());
            } catch (Exception e) {
                android.util.Log.w("vxi", "blackout: display " + d.getDisplayId(), e);   // esa pantalla no admite ventanas nuestras | display refused
            }
        }
    }

    // Enciende todas | wake all of them
    static void wakeAll() {
        waking = true;
        for (BlackoutActivity a : new ArrayList<>(live)) a.finish();
    }

    @Override protected void onCreate(Bundle b) {
        super.onCreate(b);
        if (waking || !SetupService.running) { finish(); return; }
        Lang.init(this);
        View v = new View(this);
        v.setBackgroundColor(Color.BLACK);
        v.setKeepScreenOn(true);
        setContentView(v);
        WindowManager.LayoutParams lp = getWindow().getAttributes();
        lp.screenBrightness = WindowManager.LayoutParams.BRIGHTNESS_OVERRIDE_OFF;   // 0: el mínimo (en muchas pantallas, la luz apagada) | 0 = minimum
        lp.layoutInDisplayCutoutMode = WindowManager.LayoutParams.LAYOUT_IN_DISPLAY_CUTOUT_MODE_ALWAYS;
        getWindow().setAttributes(lp);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        getWindow().setNavigationBarColor(Color.BLACK); getWindow().setStatusBarColor(Color.BLACK);
        WindowInsetsController c = getWindow().getInsetsController();
        if (c != null) { c.hide(WindowInsets.Type.systemBars()); c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE); }
        live.add(this);
        shownAt = System.currentTimeMillis();
        if (getDisplay() == null || getDisplay().getDisplayId() == Display.DEFAULT_DISPLAY)
            Toast.makeText(this, SetupService.t("Toca la pantalla o pulsa un botón del mando para encenderla.",
                    "Touch the screen or press a controller button to wake it."), Toast.LENGTH_LONG).show();
        ui.post(watch);
    }

    // Se encienden solas al acabar la preparación (bien, mal o cancelada) | wake on their own when setup ends
    private final Runnable watch = new Runnable() {
        @Override public void run() {
            if (!SetupService.running) { wakeAll(); return; }
            ui.postDelayed(this, 500);
        }
    };

    @Override protected void onDestroy() { ui.removeCallbacks(watch); live.remove(this); super.onDestroy(); }

    // Medio segundo de gracia al abrir: que el propio toque o botón que la abrió no la cierre | ignore the press that opened it
    private boolean armed() { return System.currentTimeMillis() - shownAt > 500; }

    @Override public boolean dispatchTouchEvent(MotionEvent e) {
        if (e.getActionMasked() == MotionEvent.ACTION_DOWN && armed()) wakeAll();
        return true;
    }

    @Override public boolean dispatchKeyEvent(KeyEvent e) {
        int k = e.getKeyCode();
        if (k == KeyEvent.KEYCODE_VOLUME_UP || k == KeyEvent.KEYCODE_VOLUME_DOWN || k == KeyEvent.KEYCODE_VOLUME_MUTE) return super.dispatchKeyEvent(e);
        if (e.getAction() == KeyEvent.ACTION_DOWN && armed()) wakeAll();
        return true;   // no pasa a la pantalla de preparación | not passed on to the setup screen
    }

    // Sticks, cruceta analógica y gatillos: solo un movimiento claro (no la deriva del stick) | sticks, hat, triggers: clear moves only
    private static final int[] AXES = { MotionEvent.AXIS_X, MotionEvent.AXIS_Y, MotionEvent.AXIS_Z, MotionEvent.AXIS_RZ,
            MotionEvent.AXIS_HAT_X, MotionEvent.AXIS_HAT_Y, MotionEvent.AXIS_LTRIGGER, MotionEvent.AXIS_RTRIGGER,
            MotionEvent.AXIS_BRAKE, MotionEvent.AXIS_GAS };
    @Override public boolean dispatchGenericMotionEvent(MotionEvent e) {
        if ((e.getSource() & (InputDevice.SOURCE_JOYSTICK | InputDevice.SOURCE_GAMEPAD)) != 0 && armed()) {
            for (int a : AXES) if (Math.abs(e.getAxisValue(a)) > 0.6f) { wakeAll(); break; }
        } else if ((e.getSource() & InputDevice.SOURCE_CLASS_POINTER) != 0 && e.getActionMasked() == MotionEvent.ACTION_BUTTON_PRESS && armed()) {
            wakeAll();
        }
        return true;
    }

    @Override public void onBackPressed() { wakeAll(); }
}
