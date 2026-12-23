#include "audio/core/AudioMixer.h"
#include <cstdio>

int main()
{
    audio::AudioMixer::RoomMix mix;
    int cases = 0;
    for (int n : {128, 1, 4096, 65})
    for (int channels : {2, 4})
    for (bool split : {false, true})
    for (bool mute : {false, true})
    for (float master : {0.f, .5f}) {
        audio::SamplesBuffer out(channels, n);
        mix.prepare(n);
        mix.gain.store(.5f);
        mix.separateClick.store(split);
        mix.muted.store(mute);
        for (int c = 0; c < 2; ++c) {
            for (int i = 0; i < n; ++i) {
                mix.main.set(c, i, (c + 1) * .125f);
                mix.remote.set(c, i, .5f);
                mix.click.set(c, i, (c + 1) * .0625f);
            }
        }
        mix.finish(out, master);
        const bool aux = split && channels == 4;
        for (int c = 0; c < channels; ++c) {
            const float click = (c % 2 + 1) * .0625f;
            const float main = (c + 1) * .125f + (mute ? 0.f : .25f);
            const float expected = c < 2 ? master * (main + (aux ? 0.f : click)) : (aux ? click : 0.f);
            for (int i = 0; i < n; ++i) {
                if (out.get(c, i) != expected) {
                    std::fprintf(stderr, "Routing mismatch in case %d, channel %d, frame %d\n", cases, c, i);
                    return 1;
                }
            }
        }
        ++cases;
    }
    std::printf("Passed %d standalone routing cases\n", cases);
}
