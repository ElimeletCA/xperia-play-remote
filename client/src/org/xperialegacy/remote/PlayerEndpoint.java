package org.xperialegacy.remote;

import android.app.Service;
import android.content.Intent;
import android.os.Handler;
import android.os.IBinder;
import android.os.Message;
import android.os.Messenger;

public final class PlayerEndpoint extends Service {
    static IsolatedPlayerActivity active;

    private final Messenger endpoint = new Messenger(new Handler() {
        @Override public void handleMessage(Message message) {
            IsolatedPlayerActivity player = active;
            if (player != null && message.what == 1
                && player.ownsSession(message.getData().getString("token"))) {
                player.cooperativeStop();
            }
        }
    });

    @Override public IBinder onBind(Intent intent) { return endpoint.getBinder(); }
}
