package org.jamtaba.listener;

import java.util.List;

/** One clock per session. The same offset is used for all tracks in a block. */
final class IntervalMixer {
    static final int RATE = 48000;
    private double remainder;

    int nextFrames(int bpm, int bpi) {
        if (bpm <= 0 || bpi <= 0) throw new IllegalArgumentException();
        double frames = remainder + 60.0 * RATE * bpi / bpm;
        if (frames > Integer.MAX_VALUE / 2) throw new IllegalArgumentException();
        int rounded = (int)Math.round(frames);
        remainder = frames - rounded;
        return rounded;
    }

    static final class Track {
        final short[] samples;
        final int channels;
        final int rate;

        Track(short[] samples, int channels, int rate) {
            if ((channels != 1 && channels != 2) || samples.length % channels != 0
                    || rate < 8000 || rate > 96000) throw new IllegalArgumentException();
            this.samples = samples;
            this.channels = channels;
            this.rate = rate;
        }

        private int interpolate(int index, int fraction) {
            int next = index + channels < samples.length ? index + channels : index;
            return (int)(samples[index] + ((long)samples[next] - samples[index]) * fraction / RATE);
        }
    }

    // Missing frames are silent. Absolute positions keep phase across output blocks.
    static void mix(List<Track> tracks, int offset, short[] output) {
        if (offset < 0 || output.length % 2 != 0 || tracks.size() > 64)
            throw new IllegalArgumentException();
        int divisor = Math.max(1, tracks.size());
        for (int i = 0; i < output.length; i += 2) {
            int left = 0, right = 0;
            for (int t = 0; t < tracks.size(); t++) {
                Track track = tracks.get(t);
                long position = ((long)offset + i / 2) * track.rate;
                long index = position / RATE * track.channels;
                if (index >= track.samples.length) continue;
                int fraction = (int)(position % RATE);
                int sample = track.interpolate((int)index, fraction);
                left += sample;
                right += track.channels == 1 ? sample : track.interpolate((int)index + 1, fraction);
            }
            output[i] = (short)(left / divisor);
            output[i + 1] = (short)(right / divisor);
        }
    }
}
