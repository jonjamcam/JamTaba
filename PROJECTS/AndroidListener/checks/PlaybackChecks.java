package org.jamtaba.listener;

import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;

public final class PlaybackChecks {
    public static void main(String[] args) {
        Playback state = new Playback();
        List<String> events = new ArrayList<>();
        Runnable observer = () -> events.add(state.room() + "/" + state.loading());
        state.observe(observer);
        state.update("A", Playback.Phase.CONNECTING);
        state.update("A", Playback.Phase.PLAYING);
        state.update("A", Playback.Phase.BUFFERING);
        state.remove(observer);
        state.update("A", Playback.Phase.PLAYING);
        state.update("B", Playback.Phase.CONNECTING);
        state.observe(observer);
        state.update(null, Playback.Phase.IDLE);
        if (!events.equals(Arrays.asList("null/false", "A/true", "A/false", "A/true",
                "B/true", "null/false"))) throw new AssertionError(events);
    }
}
