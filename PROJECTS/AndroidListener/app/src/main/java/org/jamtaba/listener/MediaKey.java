package org.jamtaba.listener;

import android.view.KeyEvent;

/** Uses only compile-time Android constants so dispatch rules can run on a host JVM. */
enum MediaKey {
    PLAY, STOP, IGNORE, UNHANDLED;

    static MediaKey resolve(int code, int action, int repeats, boolean active) {
        boolean play;
        switch (code) {
            case KeyEvent.KEYCODE_HEADSETHOOK:
            case KeyEvent.KEYCODE_MEDIA_PLAY_PAUSE:
                play = !active;
                break;
            case KeyEvent.KEYCODE_MEDIA_PLAY:
                play = true;
                break;
            case KeyEvent.KEYCODE_MEDIA_PAUSE:
            case KeyEvent.KEYCODE_MEDIA_STOP:
                play = false;
                break;
            default:
                return UNHANDLED;
        }
        if (action != KeyEvent.ACTION_DOWN || repeats != 0 || play == active) return IGNORE;
        return play ? PLAY : STOP;
    }
}
