#include "audio/core/AudioMixer.h"

void audio::AudioMixer::RoomMix::prepare(unsigned frames)
{
    for (auto* buffer : {&main, &remote, &click, &loops, &loopBlock}) {
        buffer->setFrameLenght(frames);
        buffer->zero();
    }
}

void audio::AudioMixer::RoomMix::finish(SamplesBuffer& output, float master)
{
    remote.applyGain(muted.load() ? 0.f : gain.load(), 1.f);
    const auto peak = remote.computePeak();
    left.store(qMax(left.load(), peak.getLeftPeak()));
    right.store(qMax(right.load(), peak.getRightPeak()));
    main.add(remote);
    const bool split = separateClick.load() && output.getChannels() >= 4;
    if (split) loops.add(click);
    else main.add(click);
    main.applyGain(master, 1.f);
    // SamplesBuffer::add(buffer) treats wider destinations as mono expansion.
    // Write each hardware channel explicitly, keeping the master bus stereo.
    output.zero();
    for (int c = 0; c < qMin(2, output.getChannels()); ++c) {
        output.add(c, main.getSamplesArray(c), main.getFrameLenght());
        if (output.getChannels() >= 4) output.add(c + 2, loops.getSamplesArray(c), loops.getFrameLenght());
    }
}
