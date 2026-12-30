package org.jamtaba.listener;

import static android.view.KeyEvent.*;
import static org.jamtaba.listener.MediaKey.*;

public final class MediaKeyChecks {
    private static void expect(MediaKey expected, MediaKey actual) {
        if (expected != actual) throw new AssertionError("Expected " + expected + ", got " + actual);
    }

    public static void main(String[] args) {
        for (int key : new int[]{KEYCODE_HEADSETHOOK, KEYCODE_MEDIA_PLAY_PAUSE}) {
            expect(STOP, resolve(key, ACTION_DOWN, 0, true));
            expect(IGNORE, resolve(key, ACTION_UP, 0, false));
            expect(IGNORE, resolve(key, ACTION_DOWN, 1, false));
            expect(PLAY, resolve(key, ACTION_DOWN, 0, false));
        }
        expect(IGNORE, resolve(KEYCODE_MEDIA_PLAY, ACTION_DOWN, 0, true));
        expect(PLAY, resolve(KEYCODE_MEDIA_PLAY, ACTION_DOWN, 0, false));
        expect(STOP, resolve(KEYCODE_MEDIA_PAUSE, ACTION_DOWN, 0, true));
        expect(STOP, resolve(KEYCODE_MEDIA_STOP, ACTION_DOWN, 0, true));
        expect(IGNORE, resolve(KEYCODE_MEDIA_STOP, ACTION_DOWN, 0, false));
        expect(UNHANDLED, resolve(KEYCODE_VOLUME_UP, ACTION_DOWN, 0, true));
    }
}
