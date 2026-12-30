package org.jamtaba.listener;

import org.json.*;
import java.io.*;
import java.net.*;
import java.nio.charset.StandardCharsets;
import java.util.*;
import java.util.regex.*;

final class Directory {
    static final String NINBOT = "https://ninbot.com/app/servers.php";
    static final String COCKOS = "http://autosong.ninjam.com/serverlist.php";
    private static final Pattern LABEL = Pattern.compile("[a-z0-9](?:[a-z0-9-]{0,61}[a-z0-9])?");
    private static final Pattern RECORD = Pattern.compile(
        "^SERVER\\s+\"([^\"]+)\"\\s+\"(\\d{1,3}) BPM/(\\d{1,3})\"\\s+\"(\\d{1,3})/(\\d{1,3}):([^\"]*)\"$");

    static String endpoint(String input) {
        String[] parts = input.trim().toLowerCase(Locale.ROOT).split(":", -1);
        if (parts.length != 2 || parts[0].length() > 253 || parts[0].endsWith(".onion")
                || !parts[1].matches("[0-9]{1,5}")) return null;
        for (String label : parts[0].split("\\.", -1))
            if (!LABEL.matcher(label).matches()) return null;
        int port = Integer.parseInt(parts[1]);
        return port > 0 && port <= 65535 ? parts[0] + ":" + port : null;
    }

    static String radio(String address) {
        if ("ninbot.rootsociety.nl:8001".equals(address)) return "https://ninbot.rootsociety.nl/live";
        return address != null && address.matches("ninbot\\.com:(2049|205[0-4])")
            ? "https://ninbot.com/radio/" + address.substring(11) : null;
    }

    static final class Room {
        final String summary;
        final boolean playable;
        final int occupancy;
        Room(List<String> names, int total, int capacity, int bpm, int bpi, boolean playable) {
            String count = total < 0 ? "Unknown occupancy" : total + (capacity > 0 ? "/" + capacity : "") + " listed";
            String tempo = bpm > 0 && bpi > 0 ? " · " + bpm + " BPM / " + bpi + " BPI" : "";
            summary = count + tempo + (names.isEmpty() ? "" : "\n" + String.join(", ", names));
            this.playable = playable;
            occupancy = total;
        }
    }

    private static void addName(List<String> names, String raw) {
        String name = raw.split("@", 2)[0].replaceAll("[\\p{Cc}\\p{Cf}]", "").trim();
        if (!name.isEmpty() && names.size() < 64) names.add(name.substring(0, Math.min(64, name.length())));
    }

    static Map<String, Room> parse(String body, boolean cockos) throws JSONException {
        Map<String, Room> rooms = new LinkedHashMap<>();
        if (cockos) {
            for (String line : body.split("\n")) {
                Matcher m = RECORD.matcher(line.trim());
                if (!m.matches()) continue;
                String key = endpoint(m.group(1));
                if (key == null) continue;
                int count = Integer.parseInt(m.group(4));
                List<String> names = new ArrayList<>();
                if (count > 0) {
                    for (String name : m.group(6).split(",")) {
                        if ("ninbot_".equalsIgnoreCase(name.trim())) count--;
                        else addName(names, name);
                    }
                }
                rooms.put(key, new Room(names, count, Integer.parseInt(m.group(5)),
                        Integer.parseInt(m.group(2)), Integer.parseInt(m.group(3)), radio(key) != null));
                if (rooms.size() >= 256) break;
            }
        } else {
            JSONArray servers = new JSONObject(body).getJSONArray("servers");
            for (int i = 0; i < servers.length() && rooms.size() < 256; i++) {
                JSONObject server = servers.optJSONObject(i);
                if (server == null) continue;
                String key = endpoint(server.optString("name"));
                if (key == null) continue;
                List<String> names = new ArrayList<>();
                JSONArray users = server.optJSONArray("users");
                if (users != null) for (int j = 0; j < users.length(); j++) {
                    JSONObject user = users.optJSONObject(j);
                    if (user != null) addName(names, user.optString("name"));
                }
                rooms.put(key, new Room(names, users == null ? server.optInt("user_count", -1) : users.length(),
                        server.optInt("user_max", server.optInt("user_limit")), server.optInt("bpm"),
                        server.optInt("bpi"), server.optString("ssl_stream").equals(radio(key))));
            }
        }
        return rooms;
    }

    static Map<String, Room> streams(Map<String, Room> rooms) {
        Map<String, Room> result = new LinkedHashMap<>();
        List<Map.Entry<String, Room>> playable = new ArrayList<>();
        for (Map.Entry<String, Room> entry : rooms.entrySet())
            if (entry.getValue().playable && entry.getValue().occupancy > 0) playable.add(entry);
        playable.sort((a, b) -> Integer.compare(b.getValue().occupancy, a.getValue().occupancy));
        for (Map.Entry<String, Room> entry : playable) result.put(entry.getKey(), entry.getValue());
        return result;
    }

    interface Fetcher {
        Map<String, Room> get(boolean cockos) throws IOException, JSONException;
    }

    static final class Snapshot {
        final Map<String, Room> rooms;
        final String source;

        Snapshot(Map<String, Room> records, String source) {
            rooms = streams(records);
            this.source = source;
        }
    }

    static Snapshot load(Fetcher fetcher) throws IOException, JSONException {
        try {
            return new Snapshot(fetcher.get(false), "Ninbot");
        } catch (IOException | JSONException unavailable) {
            if (Thread.currentThread().isInterrupted()) throw unavailable;
            // Only use the HTTP feed for occupancy. Stream targets stay fixed HTTPS URLs.
            return new Snapshot(fetcher.get(true), "Cockos fallback (HTTP)");
        }
    }

    static Map<String, Room> fetch(boolean cockos) throws IOException, JSONException {
        HttpURLConnection connection = (HttpURLConnection)new URL(cockos ? COCKOS : NINBOT).openConnection();
        connection.setInstanceFollowRedirects(false);
        connection.setConnectTimeout(6000);
        connection.setReadTimeout(6000);
        connection.setUseCaches(false);
        try {
            if (connection.getResponseCode() != 200) throw new IOException();
            try (InputStream input = connection.getInputStream()) {
                ByteArrayOutputStream bytes = new ByteArrayOutputStream();
                byte[] buffer = new byte[8192];
                long deadline = System.nanoTime() + 12_000_000_000L;
                int n;
                while ((n = input.read(buffer)) != -1) {
                    if (Thread.currentThread().isInterrupted() || System.nanoTime() > deadline
                            || bytes.size() + n > 524288) throw new IOException();
                    bytes.write(buffer, 0, n);
                }
                return parse(bytes.toString(StandardCharsets.UTF_8.name()), cockos);
            }
        } finally {
            connection.disconnect();
        }
    }
}
