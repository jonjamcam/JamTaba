package org.jamtaba.listener;

import java.io.*;
import java.util.*;

public final class ReceiveChecks implements IntervalReader.Sink {
    private final List<String> events = new ArrayList<>();
    private final IntervalReader reader = new IntervalReader();

    public void tempo(int bpm, int bpi) { events.add(bpm + "/" + bpi); }
    public void message(String user, String text) { events.add(user + " " + text); }
    public void vorbis(String user, int channel, byte[] ogg) {
        events.add(user + channel + Arrays.toString(ogg));
    }

    private void frame(int type, String payload) throws IOException {
        byte[] body = payload.getBytes(java.nio.charset.StandardCharsets.ISO_8859_1);
        ByteArrayOutputStream data = new ByteArrayOutputStream();
        DataOutputStream out = new DataOutputStream(data);
        out.writeByte(type);
        out.writeInt(Integer.reverseBytes(body.length));
        out.write(body);
        reader.read(new DataInputStream(new ByteArrayInputStream(data.toByteArray())), this);
    }

    private void check() throws IOException {
        String a = "0123456789abcdef", b = "fedcba9876543210";
        frame(2, "x\0\020\0");
        frame(4, a + "\0\0\0\0OGGv\1Alice\0");
        frame(4, b + "\0\0\0\0OGGv\2Bob\0");
        frame(5, a + "\0\3");
        frame(5, b + "\1\4");
        frame(192, "MSG\0Alice\0Hi\0\0\0");
        frame(5, a + "\1\5");
        if (!events.equals(Arrays.asList("120/16", "Bob2[4]", "Alice Hi", "Alice1[3, 5]")))
            throw new AssertionError(events);
        try {
            frame(5, a);
            throw new AssertionError("Accepted short chunk");
        } catch (IOException expected) { }

        IntervalMixer mixer = new IntervalMixer();
        if (mixer.nextFrames(120, 16) != 384000) throw new AssertionError();
        long total = 0;
        for (int i = 0; i < 137; i++) total += mixer.nextFrames(137, 16);
        if (total != 48000L * 60 * 16) throw new AssertionError(total);

        List<IntervalMixer.Track> mono = Collections.singletonList(
                new IntervalMixer.Track(new short[]{0, 100, 200}, 1, 24000));
        short[] block = new short[6];
        IntervalMixer.mix(mono, 1, block);
        if (!Arrays.equals(block, new short[]{50, 50, 100, 100, 150, 150}))
            throw new AssertionError(Arrays.toString(block));
        IntervalMixer.mix(mono, 6, block);
        if (!Arrays.equals(block, new short[6])) throw new AssertionError("Stale data");

        short[] output = new short[4];
        IntervalMixer.mix(Arrays.asList(new IntervalMixer.Track(new short[]{100}, 1, 48000),
                new IntervalMixer.Track(new short[]{200, -200}, 2, 48000)), 0, output);
        if (!Arrays.equals(output, new short[]{150, -50, 0, 0})) throw new AssertionError();
    }

    public static void main(String[] args) throws IOException { new ReceiveChecks().check(); }
}
