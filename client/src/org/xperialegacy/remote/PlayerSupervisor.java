package org.xperialegacy.remote;

import android.app.Activity;
import android.app.ActivityManager;
import android.content.ComponentName;
import android.content.Context;
import android.content.Intent;
import android.content.ServiceConnection;
import android.os.Bundle;
import android.os.Handler;
import android.os.IBinder;
import android.os.Message;
import android.os.Messenger;
import android.os.Process;
import android.os.RemoteException;
import android.os.ResultReceiver;
import android.os.SystemClock;
import java.util.List;
import org.json.JSONObject;

final class PlayerSupervisor {
    static final int FIRST_REQUEST = 200;
    private static int nextRequest = FIRST_REQUEST;

    interface Listener {
        void retry();
        void ended(boolean recoveryFailed);
        void gameQuitRequested();
    }

    private final ServerActivity parent;
    private final Listener listener;
    private final Handler clock = new Handler();
    private final PlayerRecovery policy = new PlayerRecovery();
    private Session session;

    PlayerSupervisor(ServerActivity parent, Listener listener) {
        this.parent = parent;
        this.listener = listener;
    }

    boolean busy() { return session != null; }

    boolean start(JSONObject config) {
        if (session != null) return false;
        Session next = new Session(config.toString());
        session = next;
        policy.started(SystemClock.elapsedRealtime());
        if (!parent.bindService(new Intent(parent, PlayerEndpoint.class), next, Context.BIND_AUTO_CREATE)) {
            session = null;
            return false;
        }
        clock.postDelayed(next, 250);
        return true;
    }

    void activityEnded(int request, int result) {
        Session old = session;
        if (old == null || old.request != request || result == Activity.RESULT_CANCELED) return;
        if (result == RemoteActivity.RESULT_QUIT_APPLICATION && !policy.stopping()) {
            close(old);
            listener.gameQuitRequested();
        } else if (result == Activity.RESULT_FIRST_USER || policy.stopping() && !old.userCancelled) {
            recover(old, true);
        } else {
            close(old);
            listener.ended(false);
        }
    }

    private void recover(Session old, boolean cleanExit) {
        boolean retry = policy.canRetry(cleanExit);
        close(old);
        if (retry) {
            policy.retry();
            listener.retry();
        } else listener.ended(!old.userCancelled);
    }

    void dispose() {
        if (session != null) close(session);
    }

    private void close(Session old) {
        session = null;
        clock.removeCallbacks(old);
        if (old.binder != null && old.deathLinked) old.binder.unlinkToDeath(old, 0);
        parent.unbindService(old);
    }

    private boolean matchesPlayer(int pid) {
        if (pid <= 0 || pid == Process.myPid()) return false;
        ActivityManager manager = (ActivityManager)parent.getSystemService(Context.ACTIVITY_SERVICE);
        List<ActivityManager.RunningAppProcessInfo> processes = manager.getRunningAppProcesses();
        if (processes == null) return false;
        for (ActivityManager.RunningAppProcessInfo process : processes) {
            if (process.pid == pid && process.uid == Process.myUid()
                    && (parent.getPackageName() + ":player").equals(process.processName)) return true;
        }
        return false;
    }

    private final class Session implements Runnable, ServiceConnection, IBinder.DeathRecipient {
        final int request = nextRequest++;
        final String token = SunshineIdentity.hex(SunshineIdentity.random(16));
        private String config;
        private IBinder binder;
        private boolean deathLinked;
        private boolean userCancelled;
        private int pid;
        private long lastProgress;
        private long deathDeadline;

        Session(String config) { this.config = config; }

        @Override public void onServiceConnected(ComponentName name, IBinder connected) {
            if (session != this || binder != null || policy.stopping()) return;
            binder = connected;
            try { binder.linkToDeath(this, 0); deathLinked = true; }
            catch (RemoteException lost) { binderDied(); return; }

            Intent intent = new Intent(parent, IsolatedPlayerActivity.class);
            intent.putExtra("player_token", token);
            intent.putExtra("player_setup", config);
            config = null;
            intent.putExtra("player_supervisor", new ResultReceiver(clock) {
                @Override protected void onReceiveResult(int code, Bundle status) {
                    if (session != Session.this || !token.equals(status.getString("token"))) return;
                    int reported = status.getInt("pid");
                    if (pid == 0 && matchesPlayer(reported)) pid = reported;
                    if (reported != pid || pid == 0) return;
                    if (code == 1) { userCancelled = true; policy.cancel(); }
                    long progress = status.getLong("progress");
                    if (progress > lastProgress) {
                        lastProgress = progress;
                        policy.progress(progress);
                    }
                }
            });
            parent.startActivityForResult(intent, request);
        }

        @Override public void onServiceDisconnected(ComponentName name) { }

        @Override public void binderDied() {
            clock.post(new Runnable() {
                @Override public void run() {
                    if (session != Session.this) return;
                    recover(Session.this, false);
                }
            });
        }

        @Override public void run() {
            if (session != this) return;
            long now = SystemClock.elapsedRealtime();
            PlayerRecovery.Action action = policy.check(now);
            if (action == PlayerRecovery.Action.STOP && binder != null) {
                android.util.Log.i("XperiaPlayer", "cooperative_stop pid=" + pid);
                Message stop = Message.obtain(null, 1);
                Bundle fields = new Bundle();
                fields.putString("token", token);
                stop.setData(fields);
                try { new Messenger(binder).send(stop); }
                catch (RemoteException ignored) { }
            }
            if (action == PlayerRecovery.Action.TERMINATE) {
                if (binder != null && binder.isBinderAlive() && matchesPlayer(pid) && binder.isBinderAlive()) {
                    android.util.Log.i("XperiaPlayer", "terminate_verified_player pid=" + pid);
                    Process.killProcess(pid);
                }
                deathDeadline = now + 2000;
            }
            if (deathDeadline != 0 && now >= deathDeadline) {
                // Keep the original binding and refuse a second player until death is confirmed.
                listener.ended(true);
                return;
            }
            clock.postDelayed(this, 250);
        }
    }
}
