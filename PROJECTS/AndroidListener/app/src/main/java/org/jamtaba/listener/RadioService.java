package org.jamtaba.listener;

import android.app.*;
import android.content.*;
import android.media.*;
import android.media.session.MediaSession;
import android.media.session.PlaybackState;
import android.os.*;
import android.widget.Toast;
import java.io.IOException;

public final class RadioService extends Service {
    static final Playback playback = new Playback();
    private boolean buffering;
    private boolean started;
    private static final String CHANNEL = "radio";
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final SessionTimers timers = new SessionTimers();
    private final Runnable timerTick = this::schedule;
    private final Runnable timeout = this::fail;
    private SharedPreferences prefs;
    private MediaPlayer player;
    private final SharedPreferences.OnSharedPreferenceChangeListener changes = (settings, key) -> {
        if (player != null) {
            timers.configure(SystemClock.elapsedRealtime(), sleepMinutes(), limitMinutes());
            schedule();
        }
    };

    private int sleepMinutes() { return prefs.getInt(SessionTimers.SLEEP, 0); }
    private int limitMinutes() { return prefs.getInt(SessionTimers.LIMIT, SessionTimers.DEFAULT_LIMIT); }

    private void schedule() {
        handler.removeCallbacks(timerTick);
        long now = SystemClock.elapsedRealtime();
        if (now >= timers.end()) {
            release();
            stopSelf();
            return;
        }
        long next = timers.next(now);
        if (next != SessionTimers.OFF) handler.postDelayed(timerTick, next - now);
        publish(playback.room());
    }

    private AudioFocusRequest focus;
    private AudioManager audio;
    private MediaSession session;

    private void setupMediaSession() {
        session = new MediaSession(this, "NINJAM RADIO");
        session.setFlags(MediaSession.FLAG_HANDLES_MEDIA_BUTTONS | MediaSession.FLAG_HANDLES_TRANSPORT_CONTROLS);
        ComponentName receiver = new ComponentName(this, MediaButtons.class);
        if (Build.VERSION.SDK_INT >= 31) {
            session.setMediaButtonBroadcastReceiver(receiver);
        } else {
            // Android fills in EXTRA_KEY_EVENT on this explicit pending intent.
            Intent buttons = new Intent(Intent.ACTION_MEDIA_BUTTON).setComponent(receiver);
            session.setMediaButtonReceiver(PendingIntent.getBroadcast(this, 0, buttons, 0));
        }
        session.setCallback(new MediaSession.Callback() {
            @Override public boolean onMediaButtonEvent(Intent intent) {
                return MediaButtons.handle(RadioService.this, intent) || super.onMediaButtonEvent(intent);
            }
            @Override public void onPlay() { MediaButtons.command(RadioService.this, true); }
            @Override public void onPause() { onStop(); }
            @Override public void onStop() { stopSelf(); }
        }, handler);
    }

    private void updateSession(String key, int state) {
        long actions = PlaybackState.ACTION_PLAY | PlaybackState.ACTION_PLAY_PAUSE
                | PlaybackState.ACTION_PAUSE | PlaybackState.ACTION_STOP;
        if (key != null && !key.equals(playback.room())) {
            session.setMetadata(new MediaMetadata.Builder()
                    .putString(MediaMetadata.METADATA_KEY_TITLE, key)
                    .putString(MediaMetadata.METADATA_KEY_ARTIST, "NINJAM RADIO").build());
        }
        session.setPlaybackState(new PlaybackState.Builder().setActions(actions)
                .setState(state, PlaybackState.PLAYBACK_POSITION_UNKNOWN,
                        state == PlaybackState.STATE_PLAYING ? 1f : 0f).build());
        if (key != null && !session.isActive()) session.setActive(true);
    }

    private final BroadcastReceiver noisy = new BroadcastReceiver() {
        @Override public void onReceive(Context context, Intent intent) {
            if (AudioManager.ACTION_AUDIO_BECOMING_NOISY.equals(intent.getAction())) stopSelf();
        }
    };

    @Override public void onCreate() {
        super.onCreate();
        prefs = getSharedPreferences(SessionTimers.PREFS, MODE_PRIVATE);
        prefs.registerOnSharedPreferenceChangeListener(changes);
        audio = getSystemService(AudioManager.class);
        setupMediaSession();
        getSystemService(NotificationManager.class).createNotificationChannel(
                new NotificationChannel(CHANNEL, "Radio playback", NotificationManager.IMPORTANCE_LOW));
        IntentFilter filter = new IntentFilter(AudioManager.ACTION_AUDIO_BECOMING_NOISY);
        if (Build.VERSION.SDK_INT >= 33) registerReceiver(noisy, filter, RECEIVER_NOT_EXPORTED);
        else registerReceiver(noisy, filter);
    }

    private Notification notification(String text, boolean loading) {
        PendingIntent stop = PendingIntent.getService(this, 0,
                new Intent(this, RadioService.class).setAction("stop"), PendingIntent.FLAG_IMMUTABLE);
        PendingIntent open = PendingIntent.getActivity(this, 0,
                new Intent(this, MainActivity.class).addFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP),
                PendingIntent.FLAG_IMMUTABLE);
        long now = SystemClock.elapsedRealtime();
        boolean warning = timers.warning(now);
        Notification.Builder builder = new Notification.Builder(this, CHANNEL)
                .setOnlyAlertOnce(true)
                .setSmallIcon(android.R.drawable.ic_media_play)
                .setContentTitle(getApplicationInfo().loadLabel(getPackageManager()).toString()).setContentText(text)
                .setProgress(0, 0, loading)
                .setContentIntent(open).setOngoing(true);
        if (warning) {
            Intent more = new Intent(this, RadioService.class).setAction("continue")
                    .putExtra("deadline", timers.end());
            PendingIntent extend = PendingIntent.getService(this, 1, more,
                    PendingIntent.FLAG_CANCEL_CURRENT | PendingIntent.FLAG_IMMUTABLE);
            builder.setContentText("Unattended playback ends in")
                    .setShowWhen(true).setUsesChronometer(true).setChronometerCountDown(true)
                    .setWhen(System.currentTimeMillis() + timers.end() - now)
                    .addAction(android.R.drawable.ic_media_play, "Continue listening", extend);
        }
        return builder.addAction(android.R.drawable.ic_media_pause, warning ? "Stop now" : "Stop", stop).build();
    }

    private void publish(String key) {
        Playback.Phase phase = buffering ? Playback.Phase.BUFFERING
                : started ? Playback.Phase.PLAYING : Playback.Phase.CONNECTING;
        updateSession(key, buffering ? PlaybackState.STATE_BUFFERING
                : started ? PlaybackState.STATE_PLAYING : PlaybackState.STATE_CONNECTING);
        playback.update(key, phase);
        String prefix = buffering ? "Buffering " : started ? "Playing " : "Connecting to ";
        startForeground(1, notification(prefix + key, playback.loading()));
    }

    @Override public int onStartCommand(Intent intent, int flags, int id) {
        if (intent != null && "continue".equals(intent.getAction())) {
            if (player == null) stopSelf();
            else {
                timers.extend(SystemClock.elapsedRealtime(), intent.getLongExtra("deadline", -1));
                schedule();
            }
            return START_NOT_STICKY;
        }
        release();
        String key = intent == null ? null : intent.getStringExtra("room");
        String url = Directory.radio(key);
        if (url == null) {
            stopSelf();
            return START_NOT_STICKY;
        }
        timers.room(SystemClock.elapsedRealtime(), sleepMinutes(), limitMinutes());
        publish(key);
        AudioAttributes attributes = new AudioAttributes.Builder()
                .setUsage(AudioAttributes.USAGE_MEDIA).setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build();
        try {
            MediaPlayer current = new MediaPlayer();
            player = current;
            current.setAudioAttributes(attributes);
            current.setWakeMode(this, PowerManager.PARTIAL_WAKE_LOCK);
            current.setOnInfoListener((p, what, extra) -> {
                if (p != player) return false;
                if (what == MediaPlayer.MEDIA_INFO_BUFFERING_START
                        || what == MediaPlayer.MEDIA_INFO_BUFFERING_END) {
                    buffering = what == MediaPlayer.MEDIA_INFO_BUFFERING_START;
                    publish(key);
                    return true;
                }
                return false;
            });
            current.setOnErrorListener((p, what, extra) -> {
                if (player == p) fail();
                return true;
            });
            current.setOnCompletionListener(p -> { if (player == p) stopSelf(); });
            current.setOnPreparedListener(p -> {
                if (p != player) return;
                handler.removeCallbacks(timeout);
                focus = new AudioFocusRequest.Builder(AudioManager.AUDIOFOCUS_GAIN)
                        .setAudioAttributes(attributes)
                        .setOnAudioFocusChangeListener(change -> {
                            if (player == p && change < 0) stopSelf();
                        }).build();
                if (audio.requestAudioFocus(focus) != AudioManager.AUDIOFOCUS_REQUEST_GRANTED) {
                    fail();
                    return;
                }
                try {
                    p.start();
                    started = true;
                    MediaButtons.remember(this, key);
                    schedule();
                } catch (IllegalStateException e) {
                    fail();
                }
            });
            current.setDataSource(url);
            current.prepareAsync();
            handler.postDelayed(timeout, 25000);
            schedule();
        } catch (IOException | RuntimeException e) {
            fail();
        }
        return START_NOT_STICKY;
    }

    private void fail() {
        Toast.makeText(this, "Radio playback unavailable", Toast.LENGTH_SHORT).show();
        release();
        stopSelf();
    }

    private void release() {
        handler.removeCallbacksAndMessages(null);
        if (player != null) player.release();
        player = null;
        if (focus != null) audio.abandonAudioFocusRequest(focus);
        focus = null;
        started = buffering = false;
        playback.update(null, Playback.Phase.IDLE);
    }

    @Override public void onDestroy() {
        release();
        updateSession(null, PlaybackState.STATE_STOPPED);
        session.release();
        prefs.unregisterOnSharedPreferenceChangeListener(changes);
        unregisterReceiver(noisy);
        super.onDestroy();
    }

    @Override public IBinder onBind(Intent intent) { return null; }
}
