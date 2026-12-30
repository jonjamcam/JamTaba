package org.jamtaba.listener;

import java.util.LinkedHashSet;
import java.util.Set;

/** Main-thread state shared by the service and visible activities. */
final class Playback {
    enum Phase { IDLE, CONNECTING, BUFFERING, PLAYING }
    private final Set<Runnable> listeners = new LinkedHashSet<>();
    private String room;
    private Phase phase = Phase.IDLE;

    void observe(Runnable listener) {
        listeners.add(listener);
        listener.run();
    }

    void remove(Runnable listener) { listeners.remove(listener); }
    String room() { return room; }
    Phase phase() { return phase; }
    boolean loading() { return phase == Phase.CONNECTING || phase == Phase.BUFFERING; }

    void update(String key, Phase next) {
        room = key;
        phase = next;
        for (Runnable listener : listeners) listener.run();
    }
}
