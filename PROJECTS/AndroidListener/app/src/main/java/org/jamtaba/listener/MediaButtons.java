package org.jamtaba.listener;

import android.content.*;
import android.view.KeyEvent;

/** Android can route the next headset press here after the player service exits. */
public final class MediaButtons extends BroadcastReceiver {
    private static final String STORE = "radio", LAST = "lastRoom";

    static void remember(Context context, String key) {
        context.getSharedPreferences(STORE, Context.MODE_PRIVATE).edit().putString(LAST, key).apply();
    }

    static boolean handle(Context context, Intent intent) {
        if (!Intent.ACTION_MEDIA_BUTTON.equals(intent.getAction())) return false;
        KeyEvent event = intent.getParcelableExtra(Intent.EXTRA_KEY_EVENT);
        if (event == null) return false;
        boolean active = RadioService.playback.room() != null;
        MediaKey key = MediaKey.resolve(event.getKeyCode(), event.getAction(), event.getRepeatCount(), active);
        if (key == MediaKey.UNHANDLED) return false;
        if (key != MediaKey.IGNORE) command(context, key == MediaKey.PLAY);
        return true;
    }

    static void command(Context context, boolean play) {
        boolean active = RadioService.playback.room() != null;
        if (play == active) return;
        Intent service = new Intent(context, RadioService.class);
        if (!play) {
            context.stopService(service);
            return;
        }
        String key = context.getSharedPreferences(STORE, Context.MODE_PRIVATE).getString(LAST, null);
        if (Directory.radio(key) == null) return;
        try {
            context.startForegroundService(service.putExtra("room", key));
        } catch (IllegalStateException | SecurityException denied) {
            android.util.Log.w("Radio", "Android blocked background playback", denied);
        }
    }

    @Override public void onReceive(Context context, Intent intent) {
        handle(context, intent);
    }
}
