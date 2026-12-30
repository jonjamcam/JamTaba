package org.jamtaba.listener;

import java.io.*;
import java.nio.*;
import java.util.Collections;

/** Silent device diagnostic using a small impulse train bundled only in debug builds. */
final class DecoderCheck implements IntervalReader.Sink {
    private byte[] completed;

    @Override public void tempo(int bpm, int bpi) { }
    @Override public void message(String user, String text) { }
    @Override public void vorbis(String user, int channel, byte[] ogg) { completed = ogg; }

    String run(InputStream input) throws IOException {
        ByteArrayOutputStream data = new ByteArrayOutputStream();
        byte[] chunk = new byte[4096];
        int n;
        while ((n = input.read(chunk)) != -1) {
            if (data.size() + n > 64000) throw new IOException("Fixture too large");
            data.write(chunk, 0, n);
        }
        byte[] id = new byte[16];
        id[0] = 1;
        ByteBuffer wire = ByteBuffer.allocate(5 + 27 + 5 + 17 + data.size()).order(ByteOrder.LITTLE_ENDIAN);
        wire.put((byte)4).putInt(27).put(id).putInt(data.size()).putInt(0x7647474f);
        wire.put((byte)0).put((byte)'A').put((byte)0);
        wire.put((byte)5).putInt(17 + data.size()).put(id).put((byte)1).put(data.toByteArray());
        DataInputStream frames = new DataInputStream(new ByteArrayInputStream(wire.array()));
        IntervalReader reader = new IntervalReader();
        reader.read(frames, this);
        reader.read(frames, this);
        if (completed == null) throw new IOException("No complete interval");
        IntervalMixer.Track track = VorbisDecoder.decode(completed);
        if (track.channels != 1 || track.rate != 44100 || Math.abs(track.samples.length - 11025) > 2048)
            throw new IOException("Unexpected format or duration");
        short[] stereo = new short[24000];
        IntervalMixer.mix(Collections.singletonList(track), 0, stereo);
        int peak = 0;
        for (int i = 0; i < stereo.length; i += 2) {
            if (stereo[i] != stereo[i + 1]) throw new IOException("Stereo mismatch");
            peak = Math.max(peak, Math.abs((int)stereo[i]));
        }
        if (peak < 100) throw new IOException("Silent output");
        return "Decoder check passed · " + track.samples.length + " mono frames at 44.1 kHz → 48 kHz stereo";
    }
}
