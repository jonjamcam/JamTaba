#include "AudioMixer.h"
#ifdef JAMTABA_STANDALONE
#include "audio/NinjamTrackNode.h"
#include "audio/MetronomeTrackNode.h"
#include "LocalInputNode.h"
#include "looper/Looper.h"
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
    bool hasSolo = false;
#ifdef JAMTABA_STANDALONE
    if (roomMix) roomMix->soloLoops = false;
#endif
    for (auto *node : nodes) {
        hasSolo |= node->isSoloed();
#ifdef JAMTABA_STANDALONE
        auto *input = dynamic_cast<audio::LocalInputNode *>(node);
        if (roomMix && input && input->getLooper()->masterSoloed() && !input->getLooper()->isStopped())
            roomMix->soloLoops = true;
#endif
    }
    for (auto *node : nodes) {
        bool audible = !hasSolo || node->isSoloed();
        bool muteWholeNode = node->isMuted();
#ifdef JAMTABA_STANDALONE
        auto *input = dynamic_cast<audio::LocalInputNode *>(node);
        // LocalInputNode mutes the live source before it adds loop playback.
        if (input) muteWholeNode = false;
        if (roomMix && roomMix->soloLoops) {
            audible = input && input->getLooper()->masterSoloed() && !input->getLooper()->isStopped();
        }
#endif
        // Solo changes the monitor destination only. Keep processing MIDI,
        // loop timing and the input buffer used by the network encoder.
        auto *destination = &out;
        if (muteWholeNode || !audible) {
            discard.setFrameLenght(out.getFrameLenght());
            discard.zero();
            destination = &discard;
        }
#ifdef JAMTABA_STANDALONE
        else if (roomMix) {
            if (dynamic_cast<NinjamTrackNode*>(node)) destination = &roomMix->remote;
            else if (dynamic_cast<MetronomeTrackNode*>(node)) destination = &roomMix->click;
        }
#endif
        auto messages = midiBuffer;
        node->processReplacing(in, *destination, sampleRate, messages);
    }

    if (attenuateAfterSumming) {
        int nodesConnected = nodes.size();
        if (nodesConnected > 1) // attenuate
            out.applyGain(1.0/nodesConnected, 0.0);
    }
}
