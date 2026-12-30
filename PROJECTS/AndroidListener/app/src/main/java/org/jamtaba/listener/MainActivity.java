package org.jamtaba.listener;

import android.app.Activity;
import android.content.*;
import android.os.Bundle;
import android.widget.*;
import org.json.*;
import java.util.*;
import java.util.concurrent.*;

public final class MainActivity extends Activity {
    private final ExecutorService worker = Executors.newSingleThreadExecutor();
    private final Set<String> favorites = new LinkedHashSet<>();
    private final Map<String, Directory.Room> rooms = new LinkedHashMap<>();
    private LinearLayout list;
    private TextView status;
    private Button refresh;
    private CheckBox cockos;
    private SharedPreferences prefs;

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
        prefs = getPreferences(0);
        try {
            JSONArray saved = new JSONArray(prefs.getString("rooms", "[]"));
            for (int i = 0; i < saved.length(); i++) {
                String key = Directory.endpoint(saved.optString(i));
                if (key != null) favorites.add(key);
            }
        } catch (JSONException ignored) { }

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
        TextView title = label("JamTaba Listener");
        title.setTextSize(26);
        root.addView(title);
        root.addView(button("Stop radio", () -> stopService(new Intent(this, RadioService.class))));
        EditText host = new EditText(this);
        host.setSingleLine(true);
        host.setHint("NINJAM host:port");
        root.addView(host);
        root.addView(button("Save favorite", () -> {
            String key = Directory.endpoint(host.getText().toString());
            if (key == null) {
                host.setError("Enter hostname and port 1–65535");
                return;
            }
            favorites.add(key);
            host.setText("");
            persist();
        }));
        cockos = new CheckBox(this);
        cockos.setText("Include Cockos on refresh (unencrypted HTTP)");
        cockos.setChecked(prefs.getBoolean("cockos", false));
        cockos.setOnCheckedChangeListener((v, enabled) ->
                prefs.edit().putBoolean("cockos", enabled).apply());
        root.addView(cockos);
        refresh = button("Refresh directory", this::load);
        root.addView(refresh);
        status = label("Refresh for Ninbot radio and room rosters. Counts may include bots.");
        root.addView(status);
        if ((getApplicationInfo().flags & android.content.pm.ApplicationInfo.FLAG_DEBUGGABLE) != 0) {
            Button check = new Button(this);
            check.setText("Check Vorbis decoder offline");
            TextView result = label("");
            check.setOnClickListener(v -> {
                check.setEnabled(false);
                result.setText("Checking…");
                worker.execute(() -> {
                    String message;
                    try (java.io.InputStream input = getAssets().open("check.ogg")) {
                        message = new DecoderCheck().run(input);
                    } catch (Exception e) {
                        message = "Decoder check failed · " + e.getMessage();
                    }
                    String outcome = message;
                    runOnUiThread(() -> {
                        if (isDestroyed() || isFinishing()) return;
                        result.setText(outcome);
                        check.setEnabled(true);
                    });
                });
            });
            root.addView(check);
            root.addView(result);
        }
        list = new LinearLayout(this);
        list.setOrientation(LinearLayout.VERTICAL);
        root.addView(list);
        render();
        setContentView(scroll);
    }

    private void persist() {
        prefs.edit().putString("rooms", new JSONArray(favorites).toString()).apply();
        render();
    }

    private void load() {
        boolean includeCockos = cockos.isChecked();
        refresh.setEnabled(false);
        cockos.setEnabled(false);
        status.setText("Refreshing…");
        worker.execute(() -> {
            Map<String, Directory.Room> result = new LinkedHashMap<>();
            List<String> messages = new ArrayList<>();
            for (int i = 0; i < (includeCockos ? 2 : 1); i++) {
                if (Thread.currentThread().isInterrupted()) return;
                String source = i == 0 ? "Ninbot" : "Cockos";
                try {
                    Map<String, Directory.Room> found = Directory.fetch(i == 1);
                    found.forEach(result::putIfAbsent);
                    messages.add(source + (found.isEmpty() ? " returned no valid rooms" : " " + found.size()));
                } catch (Exception e) {
                    messages.add(source + " unavailable");
                }
            }
            runOnUiThread(() -> {
                if (isDestroyed() || isFinishing()) return;
                rooms.clear();
                rooms.putAll(result);
                status.setText(String.join(" · ", messages) + "\nSnapshot · counts may include bots");
                refresh.setEnabled(true);
                cockos.setEnabled(true);
                render();
            });
        });
    }

    private void render() {
        list.removeAllViews();
        Set<String> keys = new LinkedHashSet<>(favorites);
        keys.addAll(rooms.keySet());
        for (String key : keys) {
            Directory.Room room = rooms.get(key);
            TextView title = label(key);
            title.setTextSize(19);
            list.addView(title);
            if (room != null) list.addView(label(room.summary));
            LinearLayout actions = new LinearLayout(this);
            actions.addView(button(favorites.contains(key) ? "Remove favorite" : "Favorite", () -> {
                if (!favorites.remove(key)) favorites.add(key);
                persist();
            }));
            if (room != null && room.playable) actions.addView(button("Radio", () ->
                    startForegroundService(new Intent(this, RadioService.class).putExtra("room", key))));
            list.addView(actions);
        }
    }

    @Override protected void onDestroy() {
        worker.shutdownNow();
        super.onDestroy();
    }
}
