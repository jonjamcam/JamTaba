package org.jamtaba.listener;

import java.io.*;
import java.nio.*;
import java.nio.charset.StandardCharsets;
import java.util.*;

/** One per session. Feed post-login server frames on a single worker thread. */
final class IntervalReader {
    interface Sink {
        void tempo(int bpm, int bpi);
        void vorbis(String user, int channel, byte[] ogg);
        void message(String user, String text);
    }

    private static final class Download {
        final String user;
        final int channel;
        final ByteArrayOutputStream data = new ByteArrayOutputStream();

        Download(String user, int channel) {
            this.user = user;
            this.channel = channel;
        }
    }

    private final Map<UUID, Download> pending = new HashMap<>();
    private int buffered;

    // Discard the session on IOException. Unknown frames are consumed in full.
    void read(DataInputStream input, Sink sink) throws IOException {
        int type = input.readUnsignedByte();
        int size = Integer.reverseBytes(input.readInt());
        if (size < 0 || size > 65536) throw new IOException("Invalid frame size");
        byte[] bytes = new byte[size];
        input.readFully(bytes);
        ByteBuffer frame = ByteBuffer.wrap(bytes).order(ByteOrder.LITTLE_ENDIAN);
        switch (type) {
            case 0x02:
                if (size != 4) throw new IOException("Invalid tempo");
                int bpm = frame.getShort() & 65535;
                int bpi = frame.getShort() & 65535;
                if (bpm == 0 || bpi == 0) throw new IOException("Zero tempo");
                sink.tempo(bpm, bpi);
                break;
            case 0x04:
                if (size < 26) throw new IOException("Short interval header");
                UUID id = new UUID(frame.getLong(), frame.getLong());
                frame.getInt(); // Never allocate from the sender's estimate.
                if (frame.getInt() != 0x7647474f) return; // OGGv
                int channel = frame.get() & 255;
                if (pending.size() >= 64 || pending.containsKey(id))
                    throw new IOException("Invalid outstanding interval");
                pending.put(id, new Download(field(frame), channel));
                break;
            case 0x05:
                if (size < 17) throw new IOException("Short interval chunk");
                UUID key = new UUID(frame.getLong(), frame.getLong());
                Download download = pending.get(key);
                if (download == null) return;
                boolean done = (frame.get() & 1) != 0;
                int length = frame.remaining();
                if (buffered + length > 8388608 || download.data.size() + length > 2097152)
                    throw new IOException("Interval buffer full");
                download.data.write(bytes, frame.position(), length);
                buffered += length;
                if (done) {
                    pending.remove(key);
                    buffered -= download.data.size();
                    sink.vorbis(download.user, download.channel, download.data.toByteArray());
                }
                break;
            case 0xc0:
                if ("MSG".equals(field(frame))) sink.message(field(frame), field(frame));
                break;
            default:
                break;
        }
    }

    private static String field(ByteBuffer frame) throws IOException {
        int start = frame.position();
        while (frame.hasRemaining()) {
            if (frame.get() == 0)
                return new String(frame.array(), start, frame.position() - start - 1, StandardCharsets.UTF_8);
        }
        throw new IOException("Missing string terminator");
    }
}
