package org.jamtaba.listener;

import android.app.Activity;
import android.content.*;
import android.os.Bundle;
import android.widget.*;
import android.content.res.ColorStateList;
import android.graphics.Typeface;
import android.graphics.drawable.*;
import android.view.Gravity;
import android.view.View;
import java.util.*;
import java.util.concurrent.*;

public final class MainActivity extends Activity {
    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private LinearLayout list;
    private TextView status;
    private Button refresh;
    private CompletableFuture<Directory.Snapshot> snapshot;

    private static final int INK = 0xff0d121b, PANEL = 0xff192230, MINT = 0xff67edc1;
    private static final int WHITE = 0xfff4f7ff, MUTED = 0xffb4c1d3;
    private final Map<String, Button> buttons = new HashMap<>();
    private final Runnable onPlayback = this::showPlayback;
    private LinearLayout player;
    private TextView phase, station;
    private ProgressBar progress;

    private int dp(int value) {
        return Math.round(value * getResources().getDisplayMetrics().density);
    }

    private LinearLayout column() {
        LinearLayout layout = new LinearLayout(this);
        layout.setOrientation(LinearLayout.VERTICAL);
        return layout;
    }

    private LinearLayout row() {
        LinearLayout layout = new LinearLayout(this);
        layout.setGravity(Gravity.CENTER_VERTICAL);
        return layout;
    }

    private GradientDrawable surface(int color, int radius) {
        GradientDrawable shape = new GradientDrawable();
        shape.setColor(color);
        shape.setCornerRadius(dp(radius));
        return shape;
    }

    private TextView label(String value, int size, int color, boolean bold) {
        TextView view = new TextView(this);
        view.setText(value);
        view.setTextSize(size);
        view.setTextColor(color);
        if (bold) view.setTypeface(Typeface.DEFAULT_BOLD);
        return view;
    }

    private Button button(String value, int background, int text, Runnable action) {
        Button view = new Button(this);
        view.setText(value);
        view.setAllCaps(false);
        view.setTextColor(text);
        view.setTextSize(15);
        view.setTypeface(Typeface.DEFAULT_BOLD);
        view.setBackground(new RippleDrawable(ColorStateList.valueOf(0x44888888),
                surface(background, 14), null));
        view.setMinHeight(dp(48));
        view.setPadding(dp(16), dp(8), dp(16), dp(8));
        view.setOnClickListener(v -> action.run());
        return view;
    }

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        LinearLayout root = column();
        root.setBackgroundColor(INK);
        int pad = dp(16);
        root.setOnApplyWindowInsetsListener((v, i) -> {
            v.setPadding(pad + i.getSystemWindowInsetLeft(), i.getSystemWindowInsetTop(),
                    pad + i.getSystemWindowInsetRight(), i.getSystemWindowInsetBottom());
            return i;
        });
        LinearLayout brand = row();
        brand.setPadding(0, dp(16), 0, dp(16));
        for (int height : new int[]{10, 22, 32, 16, 24, 10}) {
            View bar = new View(this);
            bar.setBackground(surface(MINT, 2));
            LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(dp(4), dp(height));
            params.setMarginEnd(dp(3));
            brand.addView(bar, params);
        }
        TextView title = label(getApplicationInfo().loadLabel(getPackageManager()).toString(), 23, WHITE, true);
        title.setLetterSpacing(0.05f);
        title.setPadding(dp(10), 0, 0, 0);
        brand.addView(title);
        root.addView(brand);

        player = column();
        player.setBackground(surface(0xff15332f, 16));
        player.setPadding(pad, dp(12), dp(12), dp(12));
        player.setAccessibilityLiveRegion(View.ACCESSIBILITY_LIVE_REGION_POLITE);
        LinearLayout controls = row();
        LinearLayout details = column();
        phase = label("", 13, MINT, true);
        station = label("", 16, WHITE, true);
        details.addView(phase);
        details.addView(station);
        details.setPadding(0, 0, dp(8), 0);
        controls.addView(details, new LinearLayout.LayoutParams(0, -2, 1));
        controls.addView(button("Stop", MINT, INK, () -> stopService(new Intent(this, RadioService.class))));
        player.addView(controls);
        progress = new ProgressBar(this, null, android.R.attr.progressBarStyleHorizontal);
        progress.setIndeterminate(true);
        progress.setIndeterminateTintList(ColorStateList.valueOf(MINT));
        player.addView(progress, new LinearLayout.LayoutParams(-1, dp(18)));
        player.setVisibility(View.GONE);
        root.addView(player);

        ScrollView scroll = new ScrollView(this);
        LinearLayout content = column();
        scroll.addView(content);
        root.addView(scroll, new LinearLayout.LayoutParams(-1, 0, 1));
        status = label("", 13, MUTED, false);
        status.setPadding(0, dp(12), 0, dp(12));
        content.addView(status);
        list = column();
        content.addView(list);
        refresh = button("Refresh rooms", PANEL, MINT, this::load);
        content.addView(refresh);
        content.setPadding(0, 0, 0, pad);
        setContentView(root);
        snapshot = previousSnapshot();
        if (snapshot == null) load();
        else observeSnapshot();
    }

    @Override protected void onStart() {
        super.onStart();
        RadioService.playback.observe(onPlayback);
    }

    @Override protected void onStop() {
        RadioService.playback.remove(onPlayback);
        super.onStop();
    }

    private void showPlayback() {
        Playback state = RadioService.playback;
        player.setVisibility(state.room() == null ? View.GONE : View.VISIBLE);
        station.setText(state.room());
        progress.setVisibility(state.loading() ? View.VISIBLE : View.GONE);
        phase.setText(switch (state.phase()) {
            case CONNECTING -> "Connecting…";
            case BUFFERING -> "Buffering…";
            case PLAYING -> "Now playing";
            case IDLE -> "";
        });
        buttons.forEach((key, button) -> {
            boolean selected = key.equals(state.room());
            String text = selected ? (state.loading() ? "Loading" : "Playing") : "Listen";
            button.setText(text);
            button.setContentDescription(text + " · " + key);
            button.setEnabled(!selected);
            button.setAlpha(selected ? 0.65f : 1f);
        });
    }

    @SuppressWarnings("unchecked")
    private CompletableFuture<Directory.Snapshot> previousSnapshot() {
        return (CompletableFuture<Directory.Snapshot>) getLastNonConfigurationInstance();
    }

    @Override public Object onRetainNonConfigurationInstance() {
        return snapshot;
    }

    private void load() {
        snapshot = CompletableFuture.supplyAsync(() -> {
            try {
                return Directory.load(Directory::fetch);
            } catch (java.io.IOException | org.json.JSONException e) {
                throw new CompletionException(e);
            }
        }, worker);
        observeSnapshot();
    }

    private void observeSnapshot() {
        refresh.setEnabled(false);
        status.setText("Refreshing…");
        snapshot.whenComplete((result, error) -> runOnUiThread(() -> {
            if (error != null) {
                render(Collections.emptyMap(), "Ninbot and Cockos unavailable. Try refreshing.");
            } else {
                render(result.rooms, result.source + " · " + (result.rooms.isEmpty() ? "No occupied rooms with supported streams. Try refreshing later."
                        : result.rooms.size() + " streaming rooms · counts may include bots"));
            }
        }));
    }

    private void render(Map<String, Directory.Room> streams, String message) {
        if (isDestroyed() || isFinishing()) return;
        refresh.setEnabled(true);
        status.setText(message);
        list.removeAllViews();
        buttons.clear();
        streams.forEach((key, room) -> {
            LinearLayout card = column();
            card.setBackground(surface(PANEL, 18));
            card.setPadding(dp(16), dp(14), dp(16), dp(16));
            LinearLayout heading = row();
            LinearLayout info = column();
            info.setPadding(0, 0, dp(8), 0);
            info.addView(label(key, 17, WHITE, true));
            TextView stats = label(room.stats, 13, MUTED, false);
            stats.setPadding(0, dp(4), 0, 0);
            info.addView(stats);
            heading.addView(info, new LinearLayout.LayoutParams(0, -2, 1));
            Button listen = button("Listen", MINT, INK, () ->
                    startForegroundService(new Intent(this, RadioService.class).putExtra("room", key)));
            buttons.put(key, listen);
            heading.addView(listen);
            card.addView(heading);
            if (!room.roster.isEmpty()) {
                TextView names = label(room.roster, 15, WHITE, false);
                names.setPadding(0, dp(10), 0, 0);
                card.addView(names);
            }
            LinearLayout.LayoutParams params = new LinearLayout.LayoutParams(-1, -2);
            params.bottomMargin = dp(12);
            list.addView(card, params);
        });
        showPlayback();
    }

    @Override protected void onDestroy() {
        if (isChangingConfigurations()) worker.shutdown();
        else worker.shutdownNow();
        super.onDestroy();
    }
}
