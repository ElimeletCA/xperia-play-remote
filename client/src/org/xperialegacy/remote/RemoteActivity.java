package org.xperialegacy.remote;

import android.app.Activity;
import android.content.Intent;
import android.graphics.Color;
import android.media.MediaPlayer;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.SystemClock;
import android.util.Log;
import android.view.Gravity;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.TextView;

public final class RemoteActivity extends Activity implements SurfaceHolder.Callback {
    private native long probeOmx();
    private native int probeMoonlight();
    private native int directOmx(android.view.Surface surface, String url, int width, int height, int fps, int frames);
    private Thread directWorker;
    private String directSource;
    private int directWidth, directHeight, directFps, directFrames;
    private static final String TAG = "XperiaRemote";
    private final Handler clock = new Handler();
    private SurfaceHolder surface;
    private TextView panel;
    private MediaPlayer player;
    private UsbRelay relay;
    private String endpoint;
    private String state = "Sin fuente";
    private String buttons = "—";
    private String motion = "Sin contactos";
    private String mode = "video";
    private long started;
    private boolean diagnostics;
    private boolean hidden;
    private boolean running;
    private int position;
    private int duration;
    private int buffering;

    private final Runnable sample = new Runnable() {
        public void run() {
            if (!running || player == null) return;
            try {
                if (player.isPlaying()) {
                    position = player.getCurrentPosition();
                    duration = player.getDuration();
                    trace("clock position_ms=" + position + " duration_ms=" + duration
                        + " buffer_pct=" + buffering + (relay == null ? "" : " relay_bytes=" + relay.bytes()));
                    draw();
                }
            } catch (IllegalStateException error) {
                trace("clock unavailable");
            }
            clock.postDelayed(this, 1000);
        }
    };

    @Override public void onCreate(Bundle saved) {
        super.onCreate(saved);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);
        FrameLayout layout = new FrameLayout(this);
        SurfaceView video = new SurfaceView(this);
        layout.addView(video, new FrameLayout.LayoutParams(-1, -1));
        panel = new TextView(this);
        panel.setTextSize(16);
        panel.setTextColor(Color.WHITE);
        panel.setBackgroundColor(0xaa000000);
        panel.setPadding(10, 4, 10, 4);
        layout.addView(panel, new FrameLayout.LayoutParams(-1, -2, Gravity.TOP));
        loadIntent(getIntent());
        if (getIntent().getBooleanExtra("native_probe", false) && endpoint == null) {
            try {
                System.loadLibrary("xperiaomx");
                long result = probeOmx();
                trace("omx_probe flags=0x" + Integer.toHexString((int)result)
                    + " result=0x" + Long.toHexString(result >>> 32));
            } catch (UnsatisfiedLinkError error) {
                trace("omx_probe link_error=" + error.getMessage());
            }
        }
        if (getIntent().getBooleanExtra("moonlight_probe", false) && endpoint == null) {
            new Thread(new Runnable() {
                public void run() {
                    try {
                        System.loadLibrary("xperiamoonlight");
                        trace("moonlight flags=0x" + Integer.toHexString(probeMoonlight()));
                    } catch (UnsatisfiedLinkError error) {
                        trace("moonlight link_error=" + error.getMessage());
                    }
                }
            }, "xperia-moonlight-probe").start();
        }
        if (getIntent().getBooleanExtra("binder_probe", false) && endpoint == null) {
            new Thread(new Runnable() {
                public void run() { LegacyOmxBinder.probe(); }
            }, "xperia-omx-probe").start();
        }
        setContentView(layout);
        video.getHolder().setType(SurfaceHolder.SURFACE_TYPE_PUSH_BUFFERS);
        video.getHolder().addCallback(this);
        draw();
    }

    @Override protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        loadIntent(intent);
        play();
    }

    private void loadIntent(Intent intent) {
        directSource = intent.getStringExtra("direct");
        if (directSource != null && !(directSource.startsWith("/mnt/sdcard/.xperia-m4/")
                || directSource.startsWith("http://"))) directSource = null;
        directWidth = intent.getIntExtra("width", 640);
        directHeight = intent.getIntExtra("height", 360);
        directFps = intent.getIntExtra("fps", 30);
        directFrames = intent.getIntExtra("frames", 120);
        String requested = intent.getStringExtra("url");
        endpoint = null;
        if (requested != null) {
            Uri uri = Uri.parse(requested);
            String scheme = uri.getScheme();
            if (("http".equals(scheme) || "httplive".equals(scheme) || "rtsp".equals(scheme))
                    && uri.getHost() != null) endpoint = requested;
        }
        mode = intent.getBooleanExtra("live", false) ? "live" : "video";
        if (relay != null) relay.stop();
        relay = null;
        if (intent.getBooleanExtra("usb", false) && endpoint != null
                && "127.0.0.1".equals(Uri.parse(endpoint).getHost())) {
            try {
                relay = new UsbRelay(Uri.parse(endpoint).getPort(), 17742);
            } catch (java.io.IOException error) {
                trace("relay_bind_error");
                endpoint = null;
            }
        }
        diagnostics = (endpoint == null && directSource == null) || intent.getBooleanExtra("controls", false);
        hidden = false;
    }

    @Override public void surfaceCreated(SurfaceHolder holder) {
        surface = holder;
        play();
    }
    @Override public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) { }
    @Override public void surfaceDestroyed(SurfaceHolder holder) {
        surface = null;
        release();
    }

    private void play() {
        release();
        position = 0;
        duration = 0;
        buffering = -1;
        state = endpoint == null ? "Sin fuente" : "Preparando";
        draw();
        if (surface == null) return;
        if (directSource != null) {
            runDirect(surface.getSurface());
            return;
        }
        if (endpoint == null) return;
        started = SystemClock.elapsedRealtime();
        final MediaPlayer active = new MediaPlayer();
        player = active;
        active.setDisplay(surface);
        active.setOnPreparedListener(new MediaPlayer.OnPreparedListener() {
            public void onPrepared(MediaPlayer current) {
                if (player != current) return;
                trace("prepared");
                state = "Reproduciendo";
                current.start();
                trace("start");
                running = true;
                clock.post(sample);
                draw();
            }
        });
        active.setOnVideoSizeChangedListener(new MediaPlayer.OnVideoSizeChangedListener() {
            public void onVideoSizeChanged(MediaPlayer current, int width, int height) {
                if (current == player) trace("video width=" + width + " height=" + height);
            }
        });
        active.setOnBufferingUpdateListener(new MediaPlayer.OnBufferingUpdateListener() {
            public void onBufferingUpdate(MediaPlayer current, int percent) {
                if (current == player) buffering = percent;
            }
        });
        active.setOnInfoListener(new MediaPlayer.OnInfoListener() {
            public boolean onInfo(MediaPlayer current, int what, int extra) {
                if (current == player) trace("info code=" + what + " extra=" + extra);
                return false;
            }
        });
        active.setOnCompletionListener(new MediaPlayer.OnCompletionListener() {
            public void onCompletion(MediaPlayer current) {
                if (current != player) return;
                position = current.getCurrentPosition();
                trace("completion position_ms=" + position);
                state = "Finalizado";
                running = false;
                draw();
            }
        });
        active.setOnErrorListener(new MediaPlayer.OnErrorListener() {
            public boolean onError(MediaPlayer current, int what, int extra) {
                if (current == player) {
                    trace("error code=" + what + " extra=" + extra);
                    state = "Error de reproducción";
                    release();
                    draw();
                }
                return true;
            }
        });
        try {
            active.setDataSource(endpoint);
            trace("source mode=" + mode);
            active.prepareAsync();
        } catch (Exception error) {
            trace("source_error type=" + error.getClass().getSimpleName());
            state = "Fuente no disponible";
            release();
            draw();
        }
    }

    private void runDirect(final android.view.Surface target) {
        if (directWorker != null && directWorker.isAlive()) return;
        final String source = directSource;
        final int w = directWidth, h = directHeight, fps = directFps, frames = directFrames;
        hidden = true;
        draw();
        directWorker = new Thread(new Runnable() {
            public void run() {
                try {
                    System.loadLibrary("xperiadirect");
                    final int decoded = directOmx(target, source, w, h, fps, frames);
                    trace("direct exit=" + decoded);
                    runOnUiThread(new Runnable() {
                        public void run() {
                            hidden = false;
                            state = "OMX: " + decoded + " cuadros";
                            draw();
                        }
                    });
                } catch (UnsatisfiedLinkError error) {
                    trace("direct link_error=" + error.getMessage());
                }
            }
        }, "xperia-direct-omx");
        directWorker.start();
    }

    private void release() {
        running = false;
        clock.removeCallbacks(sample);
        if (player != null) {
            player.release();
            player = null;
        }
    }

    @Override protected void onPause() {
        super.onPause();
        release();
    }

    @Override protected void onDestroy() {
        release();
        if (relay != null) relay.stop();
        super.onDestroy();
    }

    @Override protected void onResume() {
        super.onResume();
        if (surface != null && player == null) play();
    }

    @Override public boolean dispatchKeyEvent(KeyEvent event) {
        int key = event.getKeyCode();
        String name = key == 4 && event.getScanCode() == 305 ? "Círculo" : buttonName(key);
        if (name == null) return super.dispatchKeyEvent(event);
        boolean down = event.getAction() == KeyEvent.ACTION_DOWN;
        if (event.getRepeatCount() == 0) {
            buttons = name + (down ? " ↓" : " ↑");
            trace("key code=" + key + " scan=" + event.getScanCode() + " action=" + event.getAction());
            if (down) {
                if (key == 109) diagnostics = !diagnostics;
                else if (key == 108 && diagnostics) startActivity(new Intent(this, NativePads.class));
                else if (key == 108) play();
                else if (key == 19 && !diagnostics) hidden = false;
                else if (key == 20 && !diagnostics) hidden = true;
            }
            draw();
        }
        return true;
    }

    private String buttonName(int key) {
        switch (key) {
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
            default: return null;
        }
    }

    @Override public boolean dispatchTouchEvent(MotionEvent event) {
        // Source 0x00100008 is SOURCE_TOUCHPAD, which predates this API's
        // generic-motion callback. Sony may dispatch it as a touch event.
        if ((event.getSource() & 0x00100008) != 0x00100008) {
            return super.dispatchTouchEvent(event);
        }
        if (!diagnostics) return true;
        StringBuilder text = new StringBuilder();
        int action = event.getAction() & MotionEvent.ACTION_MASK;
        int remove = action == MotionEvent.ACTION_POINTER_UP
            ? event.getAction() >> MotionEvent.ACTION_POINTER_INDEX_SHIFT : -1;
        if (action != MotionEvent.ACTION_UP && action != MotionEvent.ACTION_CANCEL) {
            for (int i = 0; i < event.getPointerCount(); i++) {
                if (i == remove) continue;
                float x = event.getX(i), y = event.getY(i);
                boolean left = x < 502f;
                float nx = normalize(x, left ? 19f : 502f, left ? 502f : 985f);
                float ny = normalize(y, 0f, 360f);
                if (text.length() != 0) text.append('\n');
                text.append(left ? "L " : "R ").append('#').append(event.getPointerId(i))
                    .append(" xy=").append((int) x).append(',').append((int) y)
                    .append(" ejes=").append(nx).append(',').append(ny);
            }
        }
        motion = text.length() == 0 ? "Sin contactos" : text.toString();
        if (action != MotionEvent.ACTION_MOVE) {
            trace("pad action=" + action + " contacts=" + event.getPointerCount());
        }
        draw();
        return true;
    }

    private float normalize(float value, float min, float max) {
        float axis = Math.max(-1f, Math.min(1f, 2f * (value - min) / (max - min) - 1f));
        return Math.round(axis * 100f) / 100f;
    }

    private void trace(String message) {
        Log.i(TAG, "t_ms=" + SystemClock.elapsedRealtime() + " age_ms="
            + (started == 0 ? 0 : SystemClock.elapsedRealtime() - started) + " " + message);
    }

    private void draw() {
        panel.setVisibility(hidden && !diagnostics ? TextView.GONE : TextView.VISIBLE);
        if (diagnostics) panel.setText("Controles · Start nativo · Select cambia vista\n" + buttons + "\n" + motion);
        else panel.setText(state + "  " + (position / 1000) + " s · Start repite · Select controles");
    }
}
