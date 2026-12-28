#ifndef AUDIO_MIXER_H
#define AUDIO_MIXER_H

#include <QList>
#include "SamplesBuffer.h"
#ifdef JAMTABA_STANDALONE
#include <atomic>
#endif
#include <QMutex>
#include <QMap>
#include <QScopedPointer>
#include "audio/SamplesBufferResampler.h"

namespace midi {
class MidiMessage;
}

namespace audio {

class AudioNode;
class SamplesBuffer;
class LocalInputNode;

class AudioMixer
{

private:
    AudioMixer(const AudioMixer &other);

public:
    explicit AudioMixer(int sampleRate);
    ~AudioMixer();
    void process(const SamplesBuffer &in, SamplesBuffer &out, int sampleRate, const std::vector<midi::MidiMessage> &midiBuffer, bool attenuateAfterSumming = false);
#ifdef JAMTABA_STANDALONE
    struct RoomMix {
        SamplesBuffer main{2}, remote{2}, click{2}, loopBlock{2};
        SamplesBuffer aux1{2}, aux2{2}, aux3{2};
        SamplesBuffer* aux[3]{&aux1, &aux2, &aux3};
        int outputPairs = 1;
        bool soloLoops = false;
        std::atomic<int> clickPair{0}, roomPair{0};
        std::atomic<bool> muted{false};
        SamplesBuffer& destination(int pair) {
            return pair > 0 && pair < outputPairs ? *aux[pair-1] : main;
        }
        std::atomic<float> gain{1.f}, left{0.f}, right{0.f};
        void prepare(unsigned frames);
        void finish(SamplesBuffer& output, float master);
    };
    RoomMix* roomMix = nullptr;
#endif
    void addNode(AudioNode *node);
    void removeNode(AudioNode *node);

    void setSampleRate(int newSampleRate);

private:
    SamplesBuffer discard{2};
    QList<AudioNode *> nodes;
    int sampleRate;
    QMap<AudioNode *, SamplesBufferResampler> resamplers;

};

inline void AudioMixer::setSampleRate(int newSampleRate)
{
    sampleRate = newSampleRate;
}

} // namespace

#endif
