package org.jamtaba.listener;

import java.util.Map;

public final class DirectoryChecks {
    public static void main(String[] args) throws Exception {
        for (String invalid : new String[]{"a:0", "a:65536", "a.onion:123", "bad..name:123",
                "a:1:2", "http://a:2049", "a-:1", "a.onion.:2049"}) {
            if (Directory.endpoint(invalid) != null) throw new AssertionError(invalid);
        }
        if (!"a:1".equals(Directory.endpoint(" A:00001 "))) throw new AssertionError();
        String json = """
            {"servers":[{"name":"ninbot.com:2049","user_count":"9","user_max":"13",
            "ssl_stream":"https://ninbot.com/radio/2049","users":[{"name":"Alice@example.org"}]},
            {"name":"ninbot.com:2051"},
            {"name":"ninbot.com:2050","ssl_stream":"https://example.org/radio/2050"}]}
            """;
        Map<String, Directory.Room> rooms = Directory.parse(json, false);
        Directory.Room first = rooms.get("ninbot.com:2049");
        if (!first.playable || !first.summary.equals("1/13 listed\nAlice")
                || rooms.get("ninbot.com:2050").playable) throw new AssertionError(first.summary);
        if (!Directory.streams(rooms).keySet().equals(java.util.Collections.singleton("ninbot.com:2049")))
            throw new AssertionError("Expected only the supported stream");
        Map<String, Directory.Room> mixed = new java.util.LinkedHashMap<>();
        int[] counts = {-1, 0, 2, 10, 2};
        for (int i = 0; i < counts.length; i++)
            mixed.put("room" + i, new Directory.Room(java.util.Collections.emptyList(), counts[i], 12, 0, 0, true));
        String order = String.join(",", Directory.streams(mixed).keySet());
        if (!order.equals("room3,room2,room4,room1,room0")) throw new AssertionError(order);

        String text = """
            SERVER "example.org:2049" "112 BPM/16" "2/8:Alice,Bob"
            SERVER "example.org:2050" "lobby" "Public room server"
            """;
        rooms = Directory.parse(text, true);
        if (!Directory.streams(rooms).isEmpty() || rooms.size() != 1 || !rooms.get("example.org:2049").summary.equals(
                "2/8 listed · 112 BPM / 16 BPI\nAlice, Bob")) throw new AssertionError();
    }
}
