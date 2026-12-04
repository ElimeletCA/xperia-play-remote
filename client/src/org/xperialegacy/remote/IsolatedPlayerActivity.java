package org.xperialegacy.remote;

import android.content.Intent;
import android.os.Bundle;
import android.os.Handler;
import android.os.Process;
import android.os.ResultReceiver;
import android.os.SystemClock;
import org.json.JSONObject;

public final class IsolatedPlayerActivity extends RemoteActivity {
    private final Handler clock = new Handler();
    private ResultReceiver supervisor;
    private String token;
    private volatile long progress;
    private boolean stopping;
    private volatile long firstProgress;
    private final Runnable heartbeat = new Runnable() {
        @Override public void run() {
            send(0);
            clock.postDelayed(this, 500);
        }
    };

    @Override protected void acceptLocalSunshine(Intent intent) {
        if (token != null) return;
        token = intent.getStringExtra("player_token");
        supervisor = intent.getParcelableExtra("player_supervisor");
        String setup = intent.getStringExtra("player_setup");
        intent.removeExtra("player_setup");
        if (token == null || supervisor == null || setup == null || PlayerEndpoint.active != null) {
            finish();
            return;
        }
        try {
            JSONObject config = new JSONObject(setup);
            PlayerEndpoint.active = this;
            clock.post(heartbeat);
            startIsolatedSunshineSession(config);
        } catch (org.json.JSONException error) { finish(); }
    }

    boolean ownsSession(String candidate) { return token != null && token.equals(candidate); }
    void cooperativeStop() {
        stopping = true;
        stopExtendedSession();
    }

    @Override protected void onFrameReleased() {
        long now = SystemClock.elapsedRealtime();
        if (firstProgress == 0) {
            firstProgress = now;
            clock.post(new Runnable() {
                @Override public void run() {
                    if (!isFinishing()) sendNeutralController();
                }
            });
        }
        progress = now;
    }

    @Override protected void onPhysicalBack() { if (stopping) send(1); }

    @Override protected void onIsolatedCancel() { send(1); }

    private void send(int code) {
        if (supervisor == null) return;
        Bundle status = new Bundle();
        status.putString("token", token);
        status.putInt("pid", Process.myPid());
        status.putLong("progress", progress);
        supervisor.send(code, status);
    }

    @Override protected void onDestroy() {
        clock.removeCallbacks(heartbeat);
        if (PlayerEndpoint.active == this) PlayerEndpoint.active = null;
        super.onDestroy();
    }
}
