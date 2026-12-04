package org.xperialegacy.remote;

import android.app.NativeActivity;
import android.content.Intent;
import android.graphics.Color;
import android.media.MediaPlayer;
import android.net.Uri;
import android.os.Bundle;
import android.os.Handler;
import android.os.SystemClock;
import android.util.Log;
import android.util.Base64;
import java.io.DataInputStream;
import java.net.InetAddress;
import java.net.ServerSocket;
import java.net.Socket;
import org.json.JSONObject;

import android.view.Gravity;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.WindowManager;
import android.widget.FrameLayout;
import android.widget.TextView;

public class RemoteActivity extends NativeActivity implements SurfaceHolder.Callback {
    private native long probeOmx();
    private native int openSunshine(String host, String version, String gfe, String rtsp, byte[] key, byte[] iv,
        int bitrate, int width, int height, int slices);
    private native void closeSunshine();
    private native void requestSunshineStop();
    private native void sunshinePad(int buttons, int lt, int rt, int lx, int ly, int rx, int ry);
    static final int RESULT_QUIT_APPLICATION = RESULT_FIRST_USER + 1;
    private native void sunshineMouseMove(int dx, int dy);
    private native void sunshineMouseButton(int button, boolean pressed);
    private boolean quitApplication;
    private boolean mouseMode;
    private int mouseDirections;
    private int mouseButtons;
    private int mouseTicks;
    private final Handler mouseClock = new Handler();
    private final Runnable mouseMotion = new Runnable() {
        @Override public void run() {
            if (!mouseMode || mouseDirections == 0) return;
            int speed = Math.min(16, 3 + mouseTicks++ / 3);
            int x = ((mouseDirections & 8) != 0 ? speed : 0) - ((mouseDirections & 4) != 0 ? speed : 0);
            int y = ((mouseDirections & 2) != 0 ? speed : 0) - ((mouseDirections & 1) != 0 ? speed : 0);
            if (x != 0 || y != 0) sunshineMouseMove(x, y);
            mouseClock.postDelayed(this, 40);
        }
    };
    private JSONObject sunshine;
    private boolean invertLeftYAxis;
    private static JSONObject pendingLocalSession;
    private static String pendingSessionToken;
    private boolean localSession;
    private boolean localBackHeld;
    private boolean suppressSelectRelease;
    private android.app.AlertDialog localPause;

    static synchronized String queueLocalSession(JSONObject setup) {
        pendingSessionToken = SunshineIdentity.hex(SunshineIdentity.random(16));
        pendingLocalSession = setup;
        return pendingSessionToken;
    }

    private static synchronized JSONObject takeLocalSession(String token) {
        if (token == null || !token.equals(pendingSessionToken)) return null;
        JSONObject setup = pendingLocalSession;
        pendingLocalSession = null;
        pendingSessionToken = null;
        return setup;
    }

    protected void acceptLocalSunshine(Intent intent) {
        if (!"org.xperialegacy.remote.LOCAL_SESSION".equals(intent.getAction())) return;
        JSONObject setup = takeLocalSession(intent.getStringExtra("session_token"));
        intent.removeExtra("session_token");
        if (setup != null) {
            localSession = true;
            startSunshineSession(setup);
        }
    }

    protected final void startIsolatedSunshineSession(JSONObject setup) {
        localSession = true;
        startSunshineSession(setup);
    }

    private void startSunshineSession(JSONObject setup) {
        sunshine = setup;
        invertLeftYAxis = setup.has("invert_left_y") ? setup.optBoolean("invert_left_y") : ServerActivity.invertLeftY(this);
        directSource = "sunshine://session";
        directWidth = setup.optInt("width", 640);
        directHeight = setup.optInt("height", 360);
        directFps = 30;
        directFrames = setup.optInt("frames", 900);
        directRenderMode = setup.optInt("render_mode", 0);
        diagnostics = false;
        play();
    }
    private boolean extendedSession;
    private volatile boolean extendedStopRequested;
    private android.media.AudioTrack sunshineAudio;

    private void startSunshineAudio() {
        int channel = android.media.AudioFormat.CHANNEL_OUT_STEREO;
        int encoding = android.media.AudioFormat.ENCODING_PCM_16BIT;
        int size = android.media.AudioTrack.getMinBufferSize(48000, channel, encoding);
        if (size < 0) throw new IllegalStateException("AudioTrack estéreo no disponible");
        sunshineAudio = new android.media.AudioTrack(android.media.AudioManager.STREAM_MUSIC,
            48000, channel, encoding, size, android.media.AudioTrack.MODE_STREAM);
        if (sunshineAudio.getState() != android.media.AudioTrack.STATE_INITIALIZED)
            throw new IllegalStateException("AudioTrack no inicializado");
    }

    protected final int writeSunshinePcm(short[] samples) {
        if (sunshineAudio.getPlayState() != android.media.AudioTrack.PLAYSTATE_PLAYING)
            sunshineAudio.play();
        return sunshineAudio.write(samples, 0, samples.length);
    }
    private int remoteButtons;
    private int sliderNavigation;
    private int leftId=-1, rightId=-1, lx, ly, rx, ry;

    private native int probeMoonlight();
    private native int directOmx(android.view.Surface surface, String url, int width, int height, int fps,
        int frames, int renderMode, boolean decodeOrder, String capture, boolean paced, boolean minimumBuffers,
        int credits, boolean skipStaleOutput, boolean boundedRecovery);
    private Thread directWorker;
    private String directSource;
    private int directWidth, directHeight, directFps, directFrames, directRenderMode;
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
        sliderNavigation = getResources().getConfiguration().navigationHidden;
        // Keep NativeActivity's input queue and let the Java SurfaceView own video.
        getWindow().takeSurface(null);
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
        acceptLocalSunshine(getIntent());
        acceptSunshine(getIntent().getStringExtra("accept_sunshine"));
    }

    @Override protected void onNewIntent(Intent intent) {
        super.onNewIntent(intent);
        setIntent(intent);
        loadIntent(intent);
        play();
        acceptLocalSunshine(intent);
        acceptSunshine(intent.getStringExtra("accept_sunshine"));
    }

    private void loadIntent(Intent intent) {
        sunshine = null;
        directSource = intent.getStringExtra("direct");
        if (directSource != null && !(directSource.startsWith("/mnt/sdcard/.xperia-m4/")
                || directSource.startsWith("http://"))) directSource = null;
        directWidth = intent.getIntExtra("width", 640);
        directHeight = intent.getIntExtra("height", 360);
        directFps = intent.getIntExtra("fps", 30);
        directRenderMode = intent.getIntExtra("render_mode", 0);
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
        stopExtendedSession();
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

    // ADB-only setup channel. Video/audio/control never pass through this socket.
    private void acceptSunshine(final String token) {
        if (token == null || token.length() != 32) return;
        new Thread(new Runnable() {
            public void run() {
                ServerSocket listener = null;
                Socket peer = null;
                try {
                    listener = new ServerSocket(17745, 1, InetAddress.getByName("127.0.0.1"));
                    listener.setSoTimeout(18000);
                    peer = listener.accept();
                    peer.setSoTimeout(5000);
                    DataInputStream input = new DataInputStream(peer.getInputStream());
                    byte[] supplied = new byte[32];
                    input.readFully(supplied);
                    if (!token.equals(new String(supplied, "UTF-8"))) return;
                    int size = input.readInt();
                    if (size < 1 || size > 4096) return;
                    byte[] payload = new byte[size];
                    input.readFully(payload);
                    final JSONObject setup = new JSONObject(new String(payload, "UTF-8"));
                    final int frames = setup.optInt("frames", 900);
                    if (frames != 0 && (frames < 120 || (frames > 1800 && frames != 9000 && frames != 27000 && frames != 54000))) return;
                    final int width = setup.optInt("width", 640);
                    final int height = setup.optInt("height", 360);
                    if (!((width == 640 && height == 360) || (width == 854 && height == 480))) return;
                    runOnUiThread(new Runnable() {
                        public void run() {
                            startSunshineSession(setup);
                        }
                    });
                    peer.getOutputStream().write(1);
                } catch (Exception error) {
                    trace("session_config_error type=" + error.getClass().getSimpleName());
                } finally {
                    if (peer != null) try { peer.close(); } catch (Exception ignored) { }
                    if (listener != null) try { listener.close(); } catch (Exception ignored) { }
                }
            }
        }, "xperia-session-setup").start();
    }

    private void runDirect(final android.view.Surface target) {
        if (directWorker != null && directWorker.isAlive()) return;
        final String source = directSource;
        final JSONObject setup = sunshine;
        final int w = directWidth, h = directHeight, fps = directFps, frames = directFrames, mode = directRenderMode;
        final boolean testedFirmware = "R800x".equals(android.os.Build.MODEL)
            && "3.0.1.E.0.88".equals(android.os.Build.DISPLAY);
        final boolean decodeOrder = testedFirmware && fps==30 && (setup==null
            ? getIntent().getBooleanExtra("decode_order",false) : setup.optBoolean("decode_order"));
        final boolean minimumBuffers = testedFirmware && (setup==null
            ? getIntent().getBooleanExtra("minimum_buffers",false) : setup.optBoolean("minimum_buffers"));
        final boolean paced = setup==null && getIntent().getBooleanExtra("pace_file",false);
        final int credits = setup==null ? getIntent().getIntExtra("credits",0) : setup.optInt("credits",0);
        final boolean extended = setup != null && (frames==0 || frames>1800);
        extendedSession = extended;
        extendedStopRequested = false;
        hidden = true;
        draw();
        directWorker = new Thread(new Runnable() {
            public void run() {
                boolean session = false;
                try {
                    System.loadLibrary("xperiadirect");
                    if (source.equals("sunshine://session")) {
                        if (setup == null) return;
                        System.loadLibrary("xperiamoonlight");
                        startSunshineAudio();
                        byte[] key = Base64.decode(setup.getString("key"), Base64.NO_WRAP);
                        byte[] iv = Base64.decode(setup.getString("iv"), Base64.NO_WRAP);
                        setup.remove("key");
                        setup.remove("iv");
                        int status = openSunshine(setup.getString("host"), setup.getString("appversion"),
                            setup.getString("gfeversion"), setup.getString("url"),
                            key, iv, setup.optInt("bitrate", 1500), w, h, setup.optInt("slices", 1));
                        java.util.Arrays.fill(key, (byte) 0);
                        java.util.Arrays.fill(iv, (byte) 0);
                        trace("sunshine native_start=" + status);
                        if (status != 0) return;
                        session = true;
                        if ((extended || localSession) && extendedStopRequested) requestSunshineStop();
                    }
                    String capturePath = null;
                    if (session && setup.optBoolean("capture") && frames>=120 && frames<=360) {
                        java.io.File capture=java.io.File.createTempFile("m7-",".h264",getCacheDir());
                        capturePath=capture.getAbsolutePath();
                        trace("capture_file="+capture.getName());
                    }
                    final int decoded = directOmx(target,source,w,h,fps,frames,mode,decodeOrder,capturePath,paced,minimumBuffers,credits,session && setup.optBoolean("skip_stale_output"), session && setup.optBoolean("bounded_recovery"));
                    trace("direct exit=" + decoded);
                    runOnUiThread(new Runnable() {
                        public void run() {
                            hidden = false;
                            state = extended && extendedStopRequested ? "Sesión detenida" : "OMX: " + decoded + " cuadros";
                            draw();
                        }
                    });
                } catch (UnsatisfiedLinkError error) {
                    trace("direct link_error=" + error.getMessage());
                } catch (Exception error) {
                    trace("sunshine_config_error=" + error.getClass().getSimpleName());
                } finally {
                    if (session) closeSunshine();
                    if (sunshineAudio != null) {
                        sunshineAudio.release();
                        sunshineAudio = null;
                    }
                    if (localSession) runOnUiThread(new Runnable() {
                        @Override public void run() {
                            if (isFinishing()) return;
                            boolean retry = extended && !extendedStopRequested;
                            setResult(quitApplication ? RESULT_QUIT_APPLICATION : retry ? RESULT_FIRST_USER : RESULT_OK);
                            finish();
                        }
                    });
                }
            }
        }, "xperia-direct-omx");
        directWorker.start();
    }

    public final void reportFrameReleased() { onFrameReleased(); }
    protected void onFrameReleased() { }
    protected final void sendNeutralController() {
        remoteButtons = lx = ly = rx = ry = 0;
        sendSunshinePad();
    }
    protected void onIsolatedCancel() { }
    protected void onPhysicalBack() { }

    private void release() {
        running = false;
        clock.removeCallbacks(sample);
        if (player != null) {
            player.release();
            player = null;
        }
    }

    protected final void stopExtendedSession() {
        if ((extendedSession || localSession) && directWorker != null && directWorker.isAlive()) {
            extendedStopRequested = true;
            try { requestSunshineStop(); } catch (UnsatisfiedLinkError ignored) { }
        }
    }

    @Override public void onConfigurationChanged(android.content.res.Configuration config) {
        super.onConfigurationChanged(config);
        if (config.navigationHidden == sliderNavigation) return;
        sliderNavigation = config.navigationHidden;
        if (sunshine != null && directWorker != null && directWorker.isAlive()) {
            leftId = rightId = -1;
            releaseMouse();
            remoteButtons = lx = ly = rx = ry = 0;
            sendSunshinePad();
            trace("slider_navigation=" + sliderNavigation + " controller_neutral");
        }
    }

    @Override protected void onPause() {
        releaseMouse();
        stopExtendedSession();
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
        return handleKey(event.getKeyCode(),event.getScanCode(),event.getAction(),event.getRepeatCount())
            || super.dispatchKeyEvent(event);
    }

    public void reportReady() { trace("native_stream_input ready"); }

    public boolean reportKey(int key, int scan, int action) {
        return handleKey(key,scan,action,0);
    }

    private void releaseMouse() {
        mouseDirections = 0;
        mouseTicks = 0;
        mouseClock.removeCallbacks(mouseMotion);
        if ((mouseButtons & 1) != 0) sunshineMouseButton(1, false);
        if ((mouseButtons & 2) != 0) sunshineMouseButton(3, false);
        mouseButtons = 0;
    }

    private void mouseKey(int key, int scan, boolean down) {
        int bit = controllerBit(key, scan);
        if (bit != 0 && bit <= 8) {
            int previous = mouseDirections;
            if (down) mouseDirections |= bit;
            else mouseDirections &= ~bit;
            if (previous == 0 && mouseDirections != 0) mouseMotion.run();
            if (mouseDirections == 0) {
                mouseClock.removeCallbacks(mouseMotion);
                mouseTicks = 0;
            }
        } else if (bit == 0x1000 || bit == 0x2000) {
            int click = bit == 0x1000 ? 1 : 2;
            if (((mouseButtons & click) != 0) == down) return;
            if (down) mouseButtons |= click;
            else mouseButtons &= ~click;
            sunshineMouseButton(click == 1 ? 1 : 3, down);
        }
    }

    private void showLocalPause() {
        if (localPause != null && localPause.isShowing()) return;
        releaseMouse();
        leftId = rightId = -1;
        remoteButtons = lx = ly = rx = ry = 0;
        sendSunshinePad();
        localPause = new android.app.AlertDialog.Builder(this).setTitle("Xperia Remote")
            .setItems(new String[] {"Continue streaming", mouseMode ? "Use gamepad" : "Use mouse",
                "End Sunshine session and open library", "Disconnect and keep game open"},
                new android.content.DialogInterface.OnClickListener() {
                    @Override public void onClick(android.content.DialogInterface dialog, int choice) {
                        if (choice == 1) {
                            mouseMode = !mouseMode;
                            android.widget.Toast.makeText(RemoteActivity.this, mouseMode
                                ? "Mouse: D-pad to move, Cross and Circle to click" : "Gamepad active",
                                android.widget.Toast.LENGTH_SHORT).show();
                        } else if (choice == 2) {
                            confirmQuitApplication();
                        } else if (choice == 3) {
                            onIsolatedCancel();
                            stopExtendedSession();
                            if (!(RemoteActivity.this instanceof IsolatedPlayerActivity)) finish();
                        }
                    }
                }).create();
        localPause.setOnDismissListener(new android.content.DialogInterface.OnDismissListener() {
            @Override public void onDismiss(android.content.DialogInterface dialog) {
                localBackHeld = false;
                suppressSelectRelease = false;
            }
        });
        localPause.show();
    }

    private void confirmQuitApplication() {
        new android.app.AlertDialog.Builder(this).setTitle("End the Sunshine application session?")
            .setMessage("Save your progress first. Games launched by detached shortcuts may stay open on the PC.")
            .setNegativeButton("Cancel", null)
            .setPositiveButton("Close application", new android.content.DialogInterface.OnClickListener() {
                @Override public void onClick(android.content.DialogInterface dialog, int choice) {
                    quitApplication = true;
                    stopExtendedSession();
                }
            }).show();
    }

    private boolean handleKey(int key, int scan, int action, int repeat) {
        if (localSession && sunshine != null && directWorker != null && directWorker.isAlive()) {
            if (key == KeyEvent.KEYCODE_MENU || scan == 139) {
                if (action == KeyEvent.ACTION_UP) showLocalPause();
                return true;
            }
            if (key == KeyEvent.KEYCODE_BACK && scan != 305) {
                onPhysicalBack();
                localBackHeld = action == KeyEvent.ACTION_DOWN;
                return true;
            }
            if (key == 109 && ((localBackHeld && action == KeyEvent.ACTION_DOWN) || suppressSelectRelease)) {
                if (action == KeyEvent.ACTION_DOWN && !suppressSelectRelease) {
                    suppressSelectRelease = true;
                    showLocalPause();
                } else if (action == KeyEvent.ACTION_UP) suppressSelectRelease = false;
                return true;
            }
        }
        if (extendedSession && directWorker != null && directWorker.isAlive()
                && key == KeyEvent.KEYCODE_BACK && scan != 305) {
            if (action == KeyEvent.ACTION_DOWN) stopExtendedSession();
            return true;
        }
        if (sunshine != null && directWorker != null && directWorker.isAlive()) {
            if (mouseMode) {
                mouseKey(key, scan, action == KeyEvent.ACTION_DOWN);
                return true;
            }
            int bit = controllerBit(key, scan);
            if (bit != 0) {
                int previous = remoteButtons;
                if (action == KeyEvent.ACTION_DOWN) remoteButtons |= bit;
                else if (action == KeyEvent.ACTION_UP) remoteButtons &= ~bit;
                if (previous != remoteButtons) sendSunshinePad();
                return true;
            }
        }
        String name = key == 4 && scan == 305 ? "Círculo" : buttonName(key);
        if (name == null) return false;
        boolean down = action == KeyEvent.ACTION_DOWN;
        if (repeat == 0) {
            buttons = name + (down ? " ↓" : " ↑");
            trace("key code=" + key + " scan=" + scan + " action=" + action);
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

    public void reportPads(int action,int source,int first,float x1,float y1,
                           int second,float x2,float y2,int active) {
        if (sunshine == null || directWorker == null || !directWorker.isAlive()) return;
        int oldLeft=leftId, oldRight=rightId;
        int oldLx=lx, oldLy=ly, oldRx=rx, oldRy=ry;
        leftId=rightId=-1;
        lx=ly=rx=ry=0;
        if (active>0) applyPad(first,x1,y1,oldLeft,oldRight);
        if (active>1) applyPad(second,x2,y2,oldLeft,oldRight);
        if (active==2 && (action&255)!=2) trace("stream_pad_dual action="+action);
        if (lx!=oldLx || ly!=oldLy || rx!=oldRx || ry!=oldRy) sendSunshinePad();
    }

    private void applyPad(int id,float x,float y,int oldLeft,int oldRight) {
        boolean left=id==oldLeft || (id!=oldRight && x<502);
        if (left && leftId<0) { leftId=id; lx=axis(x,19,502); ly=leftStickY(y); }
        else if (!left && rightId<0) { rightId=id; rx=axis(x,502,985); ry=axis(360-y,0,360); }
    }

    private void sendSunshinePad() {
        try {
            sunshinePad(remoteButtons, (remoteButtons & 0x100) == 0 ? 0 : 255,
                (remoteButtons & 0x200) == 0 ? 0 : 255, lx, ly, rx, ry);
        } catch (UnsatisfiedLinkError ignored) { }
    }

    private int controllerBit(int key, int scan) {
        if (scan == 305) return 0x2000;
        switch (key) {
            case 19: return 1;
            case 20: return 2;
            case 21: return 4;
            case 22: return 8;
            case 23: case 96: return 0x1000;
            case 97: return 0x2000;
            case 99: return 0x4000;
            case 100: return 0x8000;
            case 102: return 0x100;
            case 103: return 0x200;
            case 108: return 0x10;
            case 109: return 0x20;
            default: return 0;
        }
    }

    private int leftStickY(float y) {
        int value = axis(360 - y, 0, 360);
        return sunshine != null && invertLeftYAxis ? -value : value;
    }

    private int axis(float value, float min, float max) {
        float normalized = normalize(value, min, max);
        float zone = Math.max(0, Math.min(40, getIntent().getIntExtra("deadzone", 12))) / 100f;
        if (Math.abs(normalized) <= zone) return 0;
        return Math.round(Math.copySign((Math.abs(normalized)-zone)/(1f-zone), normalized)*32767f);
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
        if (sunshine != null && directWorker != null && directWorker.isAlive()) {
            if (mouseMode) return true;
            lx=ly=rx=ry=0;
            int action=event.getAction() & MotionEvent.ACTION_MASK;
            int removed=action == MotionEvent.ACTION_POINTER_UP ? event.getActionIndex() : -1;
            int oldLeft=leftId, oldRight=rightId;
            leftId=rightId=-1;
            if (action != MotionEvent.ACTION_UP && action != MotionEvent.ACTION_CANCEL) {
                for (int i=0; i<event.getPointerCount(); ++i) {
                    if (i==removed) continue;
                    int id=event.getPointerId(i);
                    float x=event.getX(i), y=event.getY(i);
                    boolean left=id==oldLeft || (id!=oldRight && x<502);
                    if (left && leftId<0) { leftId=id; lx=axis(x,19,502); ly=leftStickY(y); }
                    if (!left && rightId<0) { rightId=id; rx=axis(x,502,985); ry=axis(360-y,0,360); }
                }
            }
            sendSunshinePad();
            return true;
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
