package org.jamtaba.listener;

public final class TimerChecks {
    private static final long MIN = 60000L;
    private static void check(boolean valid) {
        if (!valid) throw new AssertionError();
    }

    public static void main(String[] args) {
        SessionTimers t = new SessionTimers();
        t.room(0, 0, SessionTimers.DEFAULT_LIMIT);
        check(t.next(0) == 355 * MIN && !t.warning(354 * MIN));
        check(t.warning(355 * MIN) && t.next(355 * MIN) == 360 * MIN);
        t.extend(356 * MIN, 360 * MIN);
        check(t.end() == 716 * MIN && !t.warning(356 * MIN));
        t.extend(712 * MIN, 360 * MIN);
        check(t.end() == 716 * MIN);
        t.room(713 * MIN, 0, 360);
        check(t.end() == 1073 * MIN);
        t.configure(720 * MIN, 30, 360);
        t.room(735 * MIN, 30, 360);
        check(t.end() == 750 * MIN && !t.warning(745 * MIN));
        t.configure(740 * MIN, 0, 0);
        check(t.next(740 * MIN) == SessionTimers.OFF);
        t.room(0, 60, 30);
        t.extend(26 * MIN, 30 * MIN);
        check(t.end() == 56 * MIN);
        t.extend(52 * MIN, 56 * MIN);
        check(t.end() == 60 * MIN && !t.warning(55 * MIN));
    }
}
