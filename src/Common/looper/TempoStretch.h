#pragma once

#include "audio/core/SamplesBuffer.h"
#include <algorithm>
#include <cmath>
#include <memory>

namespace audio {

// Waveform similarity overlap-add. Both channels share one alignment so
// stereo transients and phase relationships survive the crossfade.
inline std::shared_ptr<SamplesBuffer> stretchTempo(const SamplesBuffer &source,
                                                  int frames, int rate)
{
    const int n = int(source.getFrameLenght());
    auto result = std::make_shared<SamplesBuffer>(2, frames);
    const int hop = std::min(rate / 50, std::min(n, frames) / 3);
    if (n == frames || hop < 4) {
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < frames; ++i)
                result->getSamplesArray(c)[i] = source.getSamplesArray(c)[i % n];
        return result;
    }

    for (int c = 0; c < 2; ++c)
        std::copy_n(source.getSamplesArray(c), 2 * hop, result->getSamplesArray(c));

    const int radius = hop / 3;
    for (int pos = hop; pos + hop < frames; pos += hop) {
        const int count = std::min(2 * hop, frames - pos);
        const int center = std::min(n - count, int(std::lround(double(pos) * n / frames)));
        const int low = std::max(0, center - radius);
        const int high = std::min(n - count, center + radius);
        int best = center;
        double bestScore = -2;
        // Keep the final transient at the end of the loop.
        if (pos + count == frames) {
            best = n - count;
        } else {
            auto score = [&](int candidate, int stride) {
                double dot = 0, energy = 0;
                for (int c = 0; c < 2; ++c) {
                    const float *a = result->getSamplesArray(c) + pos;
                    const float *b = source.getSamplesArray(c) + candidate;
                    for (int i = 0; i < hop; i += stride) {
                        dot += a[i] * b[i];
                        energy += a[i] * a[i] + b[i] * b[i];
                    }
                }
                const double similarity = 2 * dot / (energy + 1e-15)
                    - 0.015 * std::abs(candidate - center) / radius;
                if (similarity > bestScore) {
                    bestScore = similarity;
                    best = candidate;
                }
            };
            const int step = std::max(1, rate / 12000);
            for (int p = low; p <= high; p += step)
                score(p, step * 2);
            const int coarse = best;
            bestScore = -2;
            for (int p = std::max(low, coarse - step); p <= std::min(high, coarse + step); ++p)
                score(p, 1);
        }
        for (int c = 0; c < 2; ++c) {
            float *out = result->getSamplesArray(c) + pos;
            const float *in = source.getSamplesArray(c) + best;
            for (int i = 0; i < hop; ++i)
                out[i] += (in[i] - out[i]) * (float(i) / hop);
            std::copy(in + hop, in + count, out + hop);
        }
    }
    return result;
}
} // namespace audio
