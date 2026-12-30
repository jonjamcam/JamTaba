package org.jamtaba.listener;

import java.util.List;

/** Mix one aligned interval of interleaved PCM16 at the output sample rate. */
final class IntervalMixer {
    private double remainder;

    int nextFrames(int rate, int bpm, int bpi) {
        if (rate <= 0 || bpm <= 0 || bpi <= 0) throw new IllegalArgumentException();
        double frames = remainder + 60.0 * rate * bpi / bpm;
        if (frames > Integer.MAX_VALUE / 2) throw new IllegalArgumentException();
        remainder = frames - Math.floor(frames);
        return (int) frames;
    }

    static final class Track {
        final short[] samples;
        final int channels;

        Track(short[] samples, int channels) {
            if ((channels != 1 && channels != 2) || samples.length % channels != 0)
                throw new IllegalArgumentException();
            this.samples = samples;
            this.channels = channels;
        }
    }

    // Caller supplies a reusable stereo buffer. Missing frames are silent.
    static void mix(List<Track> tracks, int offset, short[] output) {
        if (offset < 0 || output.length % 2 != 0 || tracks.size() > 64)
            throw new IllegalArgumentException();
        int divisor = Math.max(1, tracks.size());
        for (int i = 0; i < output.length; i += 2) {
            int left = 0, right = 0;
            for (Track track : tracks) {
                long index = ((long)offset + i / 2) * track.channels;
                if (index >= track.samples.length) continue;
                left += track.samples[(int)index];
                right += track.samples[(int)index + track.channels - 1];
            }
            output[i] = (short)(left / divisor);
            output[i + 1] = (short)(right / divisor);
        }
    }
}
