#include "audio/core/AudioMixer.h"
#include <cstdio>

int main()
{
    audio::AudioMixer::RoomMix mix;
    int cases = 0;
    for (int n : {128, 1, 4096, 65})
    for (int channels : {2, 4, 6, 8})
    for (int clickPair = 0; clickPair < 4; ++clickPair)
    for (int roomPair = 0; roomPair < 4; ++roomPair)
    for (int loopPair = 0; loopPair < 4; ++loopPair)
    for (bool mute : {false, true})
    for (float master : {0.f, .5f}) {
        audio::SamplesBuffer out(channels, n);
        mix.outputPairs = channels / 2;
        mix.prepare(n);
        mix.gain.store(.5f);
        mix.clickPair.store(clickPair);
        mix.roomPair.store(roomPair);
        mix.muted.store(mute);
        for (int c = 0; c < 2; ++c) {
            for (int i = 0; i < n; ++i) {
                mix.main.set(c, i, (c + 1) * .125f);
                mix.destination(loopPair).add(c, i, .03125f);
                mix.remote.set(c, i, .5f);
                mix.click.set(c, i, (c + 1) * .0625f);
            }
        }
        mix.finish(out, master);
        for (int c = 0; c < channels; ++c) {
            const auto routed = [=](int pair) { return c/2 == (pair < channels/2 ? pair : 0); };
            float expected = c < 2 ? (c + 1) * .125f : 0.f;
            if (routed(clickPair)) expected += (c % 2 + 1) * .0625f;
            if (routed(roomPair) && !mute) expected += .25f;
            if (routed(loopPair)) expected += .03125f;
            if (c < 2) expected *= master;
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
