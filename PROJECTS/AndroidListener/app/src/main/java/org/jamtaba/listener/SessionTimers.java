package org.jamtaba.listener;

/** All timestamps are monotonic milliseconds. Keep one instance per service session. */
final class SessionTimers {
    static final String PREFS = "timers", SLEEP = "sleep", LIMIT = "unattended";
    static final int DEFAULT_LIMIT = 360;
    static final long OFF = Long.MAX_VALUE;
    private static final long WARNING = 5 * 60000L;
    private long sleepAt = OFF, limitAt = OFF;
    private int sleepMinutes, limitMinutes;

    private static long deadline(long now, int minutes) {
        return minutes > 0 ? now + minutes * 60000L : OFF;
    }

    void room(long now, int sleep, int limit) {
        configure(now, sleep, limit);
        limitAt = deadline(now, limit);
    }

    void configure(long now, int sleep, int limit) {
        if (sleep != sleepMinutes) sleepAt = deadline(now, sleep);
        if (limit != limitMinutes) limitAt = deadline(now, limit);
        sleepMinutes = sleep;
        limitMinutes = limit;
    }

    long end() { return Math.min(sleepAt, limitAt); }

    boolean warning(long now) {
        return limitAt < sleepAt && now >= limitAt - WARNING && now < limitAt;
    }

    long next(long now) {
        if (limitAt < sleepAt && now < limitAt - WARNING) return limitAt - WARNING;
        return end();
    }

    void extend(long now, long expected) {
        if (warning(now) && expected == limitAt) limitAt = deadline(now, limitMinutes);
    }
}
