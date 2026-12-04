package org.xperialegacy.remote;

import android.app.ActivityManager;
import android.app.KeyguardManager;
import android.app.Service;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.ResolveInfo;
import android.content.res.Configuration;
import android.os.IBinder;
import android.os.PowerManager;
import java.util.List;

public final class SliderService extends Service {
    private int previousNavigation;

    public static final class BootReceiver extends BroadcastReceiver {
        @Override public void onReceive(Context context, Intent intent) {
            if (Intent.ACTION_BOOT_COMPLETED.equals(intent.getAction()) && enabled(context)) {
                context.startService(new Intent(context, SliderService.class));
            }
        }
    }

    static boolean enabled(Context context) {
        return context.getSharedPreferences("slider", MODE_PRIVATE).getBoolean("openRemote", false);
    }

    static void setEnabled(Context context, boolean enabled) {
        if (!context.getSharedPreferences("slider", MODE_PRIVATE).edit().putBoolean("openRemote", enabled).commit()) {
            throw new IllegalStateException("Could not save slider preference");
        }
        Intent service = new Intent(context, SliderService.class);
        if (enabled) context.startService(service);
        else context.stopService(service);
    }

    private final BroadcastReceiver changes = new BroadcastReceiver() {
        @Override public void onReceive(Context context, Intent intent) {
            int current = getResources().getConfiguration().navigationHidden;
            boolean opened = previousNavigation == Configuration.NAVIGATIONHIDDEN_YES
                && current == Configuration.NAVIGATIONHIDDEN_NO;
            previousNavigation = current;
            if (opened && enabled(context) && atUnlockedHome()) {
                Intent remote = new Intent(context, ServerActivity.class);
                remote.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TOP
                    | Intent.FLAG_ACTIVITY_SINGLE_TOP);
                startActivity(remote);
            }
        }
    };

    @Override public void onCreate() {
        super.onCreate();
        previousNavigation = getResources().getConfiguration().navigationHidden;
        registerReceiver(changes, new IntentFilter(Intent.ACTION_CONFIGURATION_CHANGED));
    }

    @Override public int onStartCommand(Intent intent, int flags, int startId) {
        if (!enabled(this)) {
            stopSelf(startId);
            return START_NOT_STICKY;
        }
        return START_STICKY;
    }

    @Override public void onDestroy() {
        unregisterReceiver(changes);
        super.onDestroy();
    }

    @Override public IBinder onBind(Intent intent) { return null; }

    private boolean atUnlockedHome() {
        PowerManager power = (PowerManager)getSystemService(POWER_SERVICE);
        KeyguardManager keyguard = (KeyguardManager)getSystemService(KEYGUARD_SERVICE);
        if (!power.isScreenOn() || keyguard.inKeyguardRestrictedInputMode()) return false;

        ActivityManager activity = (ActivityManager)getSystemService(ACTIVITY_SERVICE);
        List<ActivityManager.RunningTaskInfo> tasks = activity.getRunningTasks(1);
        if (tasks.isEmpty() || tasks.get(0).topActivity == null) return false;
        Intent home = new Intent(Intent.ACTION_MAIN);
        home.addCategory(Intent.CATEGORY_HOME);
        for (ResolveInfo launcher : getPackageManager().queryIntentActivities(home, 0)) {
            if (launcher.activityInfo.packageName.equals(tasks.get(0).topActivity.getPackageName())
                && launcher.activityInfo.name.equals(tasks.get(0).topActivity.getClassName())) return true;
        }
        return false;
    }
}
