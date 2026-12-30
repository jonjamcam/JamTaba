package org.jamtaba.listener;

import android.app.Activity;
import android.content.*;
import android.os.Bundle;
import android.widget.*;
import java.util.*;
import java.util.concurrent.*;

public final class MainActivity extends Activity {
    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private LinearLayout list;
    private TextView status;
    private Button refresh;
    private CompletableFuture<Directory.Snapshot> snapshot;

    private TextView label(String value) {
        TextView view = new TextView(this);
        view.setText(value);
        return view;
    }

    private Button button(String value, Runnable action) {
        Button view = new Button(this);
        view.setText(value);
        view.setOnClickListener(v -> action.run());
        return view;
    }

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        ScrollView scroll = new ScrollView(this);
        LinearLayout root = new LinearLayout(this);
        root.setOrientation(LinearLayout.VERTICAL);
        scroll.addView(root);
        int pad = (int)(16 * getResources().getDisplayMetrics().density);
        scroll.setOnApplyWindowInsetsListener((v, i) -> {
            v.setPadding(pad + i.getSystemWindowInsetLeft(), pad + i.getSystemWindowInsetTop(),
                    pad + i.getSystemWindowInsetRight(), pad + i.getSystemWindowInsetBottom());
            return i;
        });
        TextView title = label(getApplicationInfo().loadLabel(getPackageManager()).toString());
        title.setTextSize(26);
        root.addView(title);
        root.addView(button("Stop radio", () -> stopService(new Intent(this, RadioService.class))));
        status = label("");
        root.addView(status);
        list = new LinearLayout(this);
        list.setOrientation(LinearLayout.VERTICAL);
        root.addView(list);
        refresh = button("Refresh rooms", this::load);
        root.addView(refresh);
        setContentView(scroll);
        snapshot = previousSnapshot();
        if (snapshot == null) load();
        else observeSnapshot();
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
        streams.forEach((key, room) -> {
            TextView title = label(key);
            title.setTextSize(19);
            list.addView(title);
            list.addView(label(room.summary));
            list.addView(button("Radio", () ->
                    startForegroundService(new Intent(this, RadioService.class).putExtra("room", key))));
        });
    }

    @Override protected void onDestroy() {
        if (isChangingConfigurations()) worker.shutdown();
        else worker.shutdownNow();
        super.onDestroy();
    }
}
