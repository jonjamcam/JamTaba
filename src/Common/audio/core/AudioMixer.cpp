#include "AudioMixer.h"
#ifdef JAMTABA_STANDALONE
#include "audio/NinjamTrackNode.h"
#include "audio/MetronomeTrackNode.h"

void audio::AudioMixer::RoomMix::prepare(unsigned frames)
{
    for (auto* buffer : {&main, &remote, &click}) {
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
    if (!split) main.add(click);
    main.applyGain(master, 1.f);
    // SamplesBuffer::add(buffer) treats wider destinations as mono expansion.
    // Write each hardware channel explicitly, keeping the master bus stereo.
    output.zero();
    for (int c = 0; c < qMin(2, output.getChannels()); ++c) {
        output.add(c, main.getSamplesArray(c), main.getFrameLenght());
        if (split) output.add(c + 2, click.getSamplesArray(c), click.getFrameLenght());
    }
}
#endif
#include "AudioNode.h"
#include <QDebug>
#include "Plugins.h"
#include "midi/MidiDriver.h"
#include <QMutexLocker>
#include "log/Logging.h"

using audio::AudioMixer;
using audio::AudioNode;
using audio::SamplesBuffer;

AudioMixer::AudioMixer(int sampleRate) :
    sampleRate(sampleRate)
{

}

void AudioMixer::addNode(AudioNode *node)
{
    nodes.append(node);
    resamplers.insert(node, SamplesBufferResampler());
}

void AudioMixer::removeNode(AudioNode *node)
{
    nodes.removeOne(node);
    resamplers.remove(node);
}

AudioMixer::~AudioMixer()
{
    qCDebug(jtAudio) << "Audio mixer destructor...";

    for (auto node : resamplers.keys()) {
        removeNode(node);
    }

    qCDebug(jtAudio) << "Audio mixer destructor finished!";
}

void AudioMixer::process(const SamplesBuffer &in, SamplesBuffer &out, int sampleRate, const std::vector<midi::MidiMessage> &midiBuffer, bool attenuateAfterSumming)
{
    static int soloedBuffersInLastProcess = 0;
    // --------------------------------------
    bool hasSoloedBuffers = soloedBuffersInLastProcess > 0;
    soloedBuffersInLastProcess = 0;
    for (auto node : nodes) {
        bool canProcess = (!hasSoloedBuffers && !node->isMuted()) || (hasSoloedBuffers && node->isSoloed());
        if (canProcess) {

            // each channel (not subchannel) will receive a full copy of incomming midi messages
            std::vector<midi::MidiMessage> midiMessages(midiBuffer.size());
            midiMessages.insert(midiMessages.begin(), midiBuffer.begin(), midiBuffer.end());

            auto* destination = &out;
#ifdef JAMTABA_STANDALONE
            if (roomMix) {
                if (dynamic_cast<NinjamTrackNode*>(node)) destination = &roomMix->remote;
                else if (dynamic_cast<MetronomeTrackNode*>(node)) destination = &roomMix->click;
            }
#endif
            node->processReplacing(in, *destination, sampleRate, midiMessages);
        }
        else { // just discard the samples if node is muted, the internalBuffer is not copyed to out buffer
            static audio::SamplesBuffer internalBuffer(2);
            static std::vector<midi::MidiMessage> emptyMidiBuffer;
            internalBuffer.setFrameLenght(out.getFrameLenght());
            node->processReplacing(in, internalBuffer, sampleRate, emptyMidiBuffer);
        }
        if (node->isSoloed())
            soloedBuffersInLastProcess++;
    }

    if (attenuateAfterSumming) {
        int nodesConnected = nodes.size();
        if (nodesConnected > 1) // attenuate
            out.applyGain(1.0/nodesConnected, 0.0);
    }
}
