package org.xperialegacy.remote;

import android.app.NativeActivity;
import android.graphics.Color;
import android.os.Bundle;
import android.os.SystemClock;
import android.util.Log;
import android.view.KeyEvent;
import android.view.WindowManager;
import android.widget.TextView;

public final class NativePads extends NativeActivity {
    private TextView panel;
    private final String heading = "Controles nativos · Atrás vuelve";
    private String key = "—";
    private String pads = "Sin contactos";
    private long lastPadUpdate;

    @Override public void onCreate(Bundle bundle) {
        super.onCreate(bundle);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        panel = new TextView(this);
        panel.setBackgroundColor(Color.BLACK);
        panel.setTextColor(Color.WHITE);
        panel.setTextSize(20);
        panel.setPadding(24, 16, 24, 16);
        setContentView(panel);
        show();
    }

    public void reportReady() {
        Log.i("XperiaRemote", "native_input ready");
    }

    public void reportKey(int code, int scan, int action) {
        key = keyName(code, scan) + (action == 0 ? " ↓" : " ↑");
        Log.i("XperiaRemote", "native_key code=" + code + " scan=" + scan + " action=" + action);
        show();
        if (code == 109 && action == 0 && panel != null) {
            panel.post(new Runnable() { public void run() { finish(); } });
        }
    }

    private String keyName(int code, int scan) {
        if (scan == 305) return "Círculo";
        switch (code) {
            case 19: return "Arriba";
            case 20: return "Abajo";
            case 21: return "Izquierda";
            case 22: return "Derecha";
            case 23: case 96: return "Cruz";
            case 97: return "Círculo";
            case 99: return "Cuadrado";
            case 100: return "Triángulo";
            case 102: return "L";
            case 103: return "R";
            case 108: return "Start";
            case 109: return "Select";
            default: return "Tecla " + code;
        }
    }

    public void reportPads(int action, int source, int first, float x1, float y1,
                           int second, float x2, float y2, int active) {
        long now = SystemClock.uptimeMillis();
        if ((action & 255) == 2 && now - lastPadUpdate < 80) return;
        lastPadUpdate = now;
        pads = active == 0 ? "Sin contactos" : contact(first, x1, y1);
        if (active == 2) pads += "\n" + contact(second, x2, y2);
        if ((action & 255) != 2) {
            Log.i("XperiaRemote", "native_pad action=" + action + " source=" + source
                + " active=" + active);
        }
        show();
    }

    private String contact(int id, float x, float y) {
        boolean left = x < 502f;
        return (left ? "L " : "R ") + "#" + id + " xy=" + (int) x + "," + (int) y
            + " ejes=" + axis(x, left ? 19 : 502, left ? 502 : 985) + "," + axis(y, 0, 360);
    }

    private float axis(float value, float min, float max) {
        return Math.round(100f * Math.max(-1f, Math.min(1f,
            2f * (value - min) / (max - min) - 1f))) / 100f;
    }

    private void show() {
        if (panel != null) panel.setText(heading + "\n\n" + key + "\n" + pads);
    }
}
