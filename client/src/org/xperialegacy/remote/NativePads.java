package org.xperialegacy.remote;

import android.app.NativeActivity;
import android.graphics.Color;
import android.os.Bundle;
import android.os.Handler;
import android.util.Log;
import android.view.WindowManager;
import android.widget.TextView;

public final class NativePads extends NativeActivity {
    private static final String TAG = "XperiaRemote";
    private final Handler timer = new Handler();
    private TextView panel;
    private int buttons;
    private int leftId = -1, rightId = -1;
    private float leftX, leftY, rightX, rightY;
    private float deadZone;
    private boolean dirty;

    /** Full input snapshot for the future transport, in Xbox axis order. */
    static final class PadState {
        final int buttons, leftTrigger, rightTrigger;
        final short lx, ly, rx, ry;
        PadState(int buttons, short lx, short ly, short rx, short ry) {
            this.buttons = buttons;
            // Optional trigger fallback for titles needing LT/RT from physical L/R.
            leftTrigger = (buttons & 0x0100) == 0 ? 0 : 255;
            rightTrigger = (buttons & 0x0200) == 0 ? 0 : 255;
            this.lx = lx; this.ly = ly; this.rx = rx; this.ry = ry;
        }
    }

    private final Runnable refresh = new Runnable() {
        public void run() {
            if (dirty && panel != null) {
                PadState s = snapshot();
                panel.setText("Controles nativos · Atrás vuelve\n\n"
                    + "Botones 0x" + Integer.toHexString(s.buttons) + " · LT/RT "
                    + s.leftTrigger + "/" + s.rightTrigger + "\n"
                    + "L " + contact(leftId, leftX, leftY) + " ejes " + s.lx + "/" + s.ly
                    + "\nR " + contact(rightId, rightX, rightY) + " ejes " + s.rx + "/" + s.ry
                    + "\nZona muerta: " + deadZone + "%");
                dirty = false;
            }
            timer.postDelayed(this, 100);
        }
    };

    @Override public void onCreate(Bundle bundle) {
        super.onCreate(bundle);
        int percent = getIntent().getIntExtra("deadzone", 12);
        deadZone = Math.max(0, Math.min(40, percent));
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        panel = new TextView(this);
        panel.setBackgroundColor(Color.BLACK);
        panel.setTextColor(Color.WHITE);
        panel.setTextSize(20);
        panel.setPadding(24, 16, 24, 16);
        setContentView(panel);
        dirty = true;
    }

    @Override public void onResume() {
        super.onResume();
        timer.post(refresh);
    }

    @Override public void onPause() {
        timer.removeCallbacks(refresh);
        buttons = 0;
        leftId = rightId = -1;
        dirty = true;
        super.onPause();
    }

    public void reportReady() { Log.i(TAG, "native_input ready"); }

    public boolean reportKey(int code, int scan, int action) {
        int bit = button(code, scan);
        if (bit == 0) return false;
        if (action == 0) buttons |= bit;
        else buttons &= ~bit;
        dirty = true;
        Log.i(TAG, "native_key code=" + code + " scan=" + scan + " action=" + action
            + " buttons=0x" + Integer.toHexString(buttons));
        if (code == 109 && action == 0 && panel != null) {
            panel.post(new Runnable() { public void run() { finish(); } });
        }
        return true;
    }

    private int button(int code, int scan) {
        if (scan == 305) return 0x2000;
        switch (code) {
            case 19: return 0x0001;
            case 20: return 0x0002;
            case 21: return 0x0004;
            case 22: return 0x0008;
            case 23: case 96: return 0x1000;
            case 97: return 0x2000;
            case 99: return 0x4000;
            case 100: return 0x8000;
            case 102: return 0x0100;
            case 103: return 0x0200;
            case 108: return 0x0010;
            case 109: return 0x0020;
            default: return 0;
        }
    }

    public void reportPads(int action, int source, int first, float x1, float y1,
                           int second, float x2, float y2, int active) {
        int oldLeft = leftId, oldRight = rightId;
        leftId = rightId = -1;
        if (active > 0) assign(first, x1, y1, oldLeft, oldRight);
        if (active > 1) assign(second, x2, y2, oldLeft, oldRight);
        dirty = true;
        if ((action & 255) != 2) {
            PadState s = snapshot();
            Log.i(TAG, "native_pad action=" + action + " source=" + source + " active=" + active
                + " left=" + leftId + " right=" + rightId
                + " lx=" + s.lx + " ly=" + s.ly + " rx=" + s.rx + " ry=" + s.ry);
        }
    }

    private void assign(int id, float x, float y, int oldLeft, int oldRight) {
        boolean left = id == oldLeft || (id != oldRight && x < 502f);
        if (left && leftId < 0) { leftId = id; leftX = x; leftY = y; }
        else if (!left && rightId < 0) { rightId = id; rightX = x; rightY = y; }
    }

    PadState snapshot() {
        return new PadState(buttons,
            leftId < 0 ? 0 : axis(leftX, 19, 502), leftId < 0 ? 0 : axis(360 - leftY, 0, 360),
            rightId < 0 ? 0 : axis(rightX, 502, 985), rightId < 0 ? 0 : axis(360 - rightY, 0, 360));
    }

    private String contact(int id, float x, float y) {
        return id < 0 ? "—" : "#" + id + " xy=" + (int)x + "," + (int)y;
    }

    private short axis(float value, float min, float max) {
        float raw = Math.max(-1f, Math.min(1f, 2f * (value - min) / (max - min) - 1f));
        float dz = deadZone / 100f;
        if (Math.abs(raw) <= dz) return 0;
        float moved = (Math.abs(raw) - dz) / (1f - dz);
        return (short)Math.round(Math.copySign(moved, raw) * 32767);
    }
}
