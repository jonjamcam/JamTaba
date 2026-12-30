package org.jamtaba.listener;

import android.media.*;
import java.io.IOException;
import java.nio.*;
import java.util.Arrays;

/** Decode a complete NINJAM OGGv download on a worker thread. */
final class VorbisDecoder {
    private static final String MIME = MediaFormat.MIMETYPE_AUDIO_VORBIS;

    private static final class Source extends MediaDataSource {
        private final byte[] data;
        Source(byte[] data) { this.data = data; }
        @Override public long getSize() { return data.length; }
        @Override public void close() { }
        @Override public int readAt(long position, byte[] buffer, int offset, int size) {
            if (size == 0) return 0;
            if (position < 0 || position >= data.length) return -1;
            int count = Math.min(size, data.length - (int)position);
            System.arraycopy(data, (int)position, buffer, offset, count);
            return count;
        }
    }

    static IntervalMixer.Track decode(byte[] ogg) throws IOException {
        if (ogg.length < 27 || ogg.length > 2097152 || ByteBuffer.wrap(ogg).getInt() != 0x4f676753)
            throw new IOException("Invalid Ogg data");
        MediaExtractor extractor = new MediaExtractor();
        try {
            extractor.setDataSource(new Source(ogg));
            if (extractor.getTrackCount() != 1) throw new IOException("Expected one audio track");
            MediaFormat format = extractor.getTrackFormat(0);
            int channels = format.getInteger(MediaFormat.KEY_CHANNEL_COUNT);
            int rate = format.getInteger(MediaFormat.KEY_SAMPLE_RATE);
            if (!MIME.equals(format.getString(MediaFormat.KEY_MIME)) || channels < 1 || channels > 2
                    || rate < 8000 || rate > 96000) throw new IOException("Unsupported stream");
            extractor.selectTrack(0);
            MediaCodec codec = MediaCodec.createDecoderByType(MIME);
            try {
                codec.configure(format, null, null, 0);
                codec.start();
                return drain(extractor, codec, channels, rate);
            } finally {
                codec.release();
            }
        } catch (RuntimeException e) {
            throw new IOException("Vorbis decoder failed", e);
        } finally {
            extractor.release();
        }
    }

    private static IntervalMixer.Track drain(MediaExtractor extractor, MediaCodec codec,
            int channels, int rate) throws IOException {
        MediaCodec.BufferInfo info = new MediaCodec.BufferInfo();
        short[] pcm = new short[16384];
        int used = 0;
        boolean sentEnd = false;
        long start = System.nanoTime();
        while (!Thread.currentThread().isInterrupted() && System.nanoTime() - start < 10_000_000_000L) {
            int input = sentEnd ? -1 : codec.dequeueInputBuffer(5000);
            if (input >= 0) {
                ByteBuffer buffer = codec.getInputBuffer(input);
                int size = extractor.readSampleData(buffer, 0);
                if (size < 0) {
                    codec.queueInputBuffer(input, 0, 0, 0, MediaCodec.BUFFER_FLAG_END_OF_STREAM);
                    sentEnd = true;
                } else {
                    codec.queueInputBuffer(input, 0, size, extractor.getSampleTime(), 0);
                    extractor.advance();
                }
            }
            int output = codec.dequeueOutputBuffer(info, input >= 0 ? 0 : 5000);
            if (output == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED) {
                MediaFormat actual = codec.getOutputFormat();
                if (actual.getInteger(MediaFormat.KEY_CHANNEL_COUNT) != channels
                        || actual.getInteger(MediaFormat.KEY_SAMPLE_RATE) != rate
                        || (actual.containsKey(MediaFormat.KEY_PCM_ENCODING)
                        && actual.getInteger(MediaFormat.KEY_PCM_ENCODING) != AudioFormat.ENCODING_PCM_16BIT))
                    throw new IOException("Unexpected PCM format");
            }
            if (output < 0) continue;
            try {
                if (info.size > 0 && (info.flags & MediaCodec.BUFFER_FLAG_CODEC_CONFIG) == 0) {
                    int count = info.size / 2;
                    if (info.size % (2 * channels) != 0 || count > 4194304 - used)
                        throw new IOException("Invalid or oversized PCM interval");
                    if (used + count > pcm.length)
                        pcm = Arrays.copyOf(pcm, Math.min(4194304, Math.max(used + count, pcm.length * 2)));
                    ByteBuffer bytes = codec.getOutputBuffer(output);
                    bytes.position(info.offset);
                    bytes.limit(info.offset + info.size);
                    bytes.order(ByteOrder.nativeOrder()).asShortBuffer().get(pcm, used, count);
                    used += count;
                }
            } finally {
                codec.releaseOutputBuffer(output, false);
            }
            if ((info.flags & MediaCodec.BUFFER_FLAG_END_OF_STREAM) != 0) {
                if (used == 0) throw new IOException("Empty Vorbis interval");
                return new IntervalMixer.Track(Arrays.copyOf(pcm, used), channels, rate);
            }
        }
        throw new IOException("Vorbis decode interrupted or timed out");
    }
}
