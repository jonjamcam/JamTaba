#include "LooperLayer.h"
#include "Looper.h"
#include "audio/Resampler.h"
#include "audio/core/SamplesBuffer.h"

#include <cstring>
#include "audio/core/PanGains.h"
#include <QDebug>

#include <QDebug>

using audio::LooperLayer;
using audio::SamplesBuffer;

LooperLayer::LooperLayer() :
    lastSamplesPerPeak(0),
    availableSamples(0),
    lastCacheComputationSample(0),
    lastCycleLenght(0),
    locked(false),
    gain(1.0),
    pan(0),
    leftGain(1),
    rightGain(1),
    muteState(MuteState::Unmuted)
{
    setPan(0); // center
}

LooperLayer::~LooperLayer()
{

}

void LooperLayer::reset()
{
    zero(); // erase layer content

    setPan(0.0);
    setGain(1.0);

    setLocked(false);

    setMuteState(LooperLayer::Unmuted);
}

void LooperLayer::zero()
{
    fades = 0;
    ++revision;
    stretchOrigin = 0;
    setPanContext(panLaw, false);
    outputPeak.store(0.f, std::memory_order_relaxed);
    std::fill(leftChannel.begin(), leftChannel.end(), static_cast<float>(0));
    std::fill(rightChannel.begin(), rightChannel.end(), static_cast<float>(0));

    availableSamples = 0;
    lastSamplesPerPeak = 0;
    lastCacheComputationSample = 0;
    peaksCache.clear();
}

void LooperLayer::setSamples(const SamplesBuffer &samples)
{
    zero();

    uint samplesToCopy = qMin(samples.getFrameLenght(), lastCycleLenght);
    if (!samplesToCopy) {
        return;
    }

    uint bytesToCopy =  samplesToCopy * sizeof(float);

    Q_ASSERT(leftChannel.capacity() >= samplesToCopy);
    Q_ASSERT(rightChannel.capacity() >= samplesToCopy);

    std::memcpy(&(leftChannel[0]), samples.getSamplesArray(0), bytesToCopy);
    if (samples.isMono())
        std::memcpy(&(rightChannel[0]), samples.getSamplesArray(0), bytesToCopy);
    else
        std::memcpy(&(rightChannel[0]), samples.getSamplesArray(1), bytesToCopy);

    availableSamples = samplesToCopy;


    // rebuild peaks cache
    lastCacheComputationSample = 0;
    peaksCache.clear();

    if (lastSamplesPerPeak) {
        while (availableSamples - lastCacheComputationSample >= lastSamplesPerPeak) { // enough samples to cache a new max peak?
            peaksCache.push_back(computeMaxPeak(lastCacheComputationSample, lastSamplesPerPeak));
            lastCacheComputationSample += lastSamplesPerPeak;
        }
    }

}

void LooperLayer::setPan(float pan)
{
    this->pan = qBound(-1.f, pan, 1.f);
    const auto gains = audio::panGains(this->pan, panLaw, postPan);
    leftGain = gains.left;
    rightGain = gains.right;
}

void LooperLayer::setPanContext(int law, bool capturedPostPan)
{
    if (law == panLaw && capturedPostPan == postPan)
        return;
    panLaw = law;
    postPan = capturedPostPan;
    setPan(pan);
}

void LooperLayer::setGain(float gain)
{
    this->gain = gain;
}

void LooperLayer::prepareForNewCycle(uint samplesInNewCycle, bool isOverdubbing)
{
    if (samplesInNewCycle > lastCycleLenght)
        resize(samplesInNewCycle);

    if (isOverdubbing)
        lastCacheComputationSample = 0; // reset max peak cache position to compute overdub peaks correctly

    lastCycleLenght = samplesInNewCycle;
}

void LooperLayer::overdub(const SamplesBuffer &samples, uint samplesToMix, uint startPosition)
{
    ++revision;
    if (!samples.isMono()) {
        float *internalChannels[] = {&(leftChannel[startPosition]), &(rightChannel[startPosition])};
        float *samplesArray[] = {samples.getSamplesArray(0), samples.getSamplesArray(1)};
        for (uint s = 0; s < samplesToMix; ++s) {
            internalChannels[0][s] += samplesArray[0][s]; // left channel
            internalChannels[1][s] += samplesArray[1][s]; // right channel
        }
    }
    else {
        float *internalChannels[] = {&(leftChannel[startPosition]), &(rightChannel[startPosition])};
        float *samplesArray = samples.getSamplesArray(0);
        for (uint s = 0; s < samplesToMix; ++s) {
            internalChannels[0][s] += samplesArray[s];
        }
    }

    if (availableSamples < startPosition + samplesToMix)
        availableSamples = startPosition + samplesToMix;

    // build peaks cache when overdubbing
    if (lastSamplesPerPeak) {
        const uint position = startPosition + samplesToMix;
        while (position - lastCacheComputationSample >= lastSamplesPerPeak) { // enough samples to cache a new max peak?
            const int peakIndex = (position/lastSamplesPerPeak) - 1;
            float lastPeak = computeMaxPeak(lastCacheComputationSample, lastSamplesPerPeak);
            if (peakIndex >= 0 && static_cast<uint>(peakIndex) < peaksCache.size())
                peaksCache[peakIndex] = lastPeak;
            else
                peaksCache.push_back(lastPeak);

            lastCacheComputationSample += lastSamplesPerPeak;
        }
    }
}

void LooperLayer::reportOutputPeak(float peak)
{
    // Keep short transients between GUI refreshes, including across audio blocks.
    float previous = outputPeak.load(std::memory_order_relaxed);
    while (peak > previous && !outputPeak.compare_exchange_weak(
               previous, peak, std::memory_order_relaxed)) {}
}

void LooperLayer::mixTo(SamplesBuffer &outBuffer, uint samplesToMix, uint intervalPosition, float looperMainGain, uint fadeFrames)
{
    const uint end = qMin(lastCycleLenght, availableSamples);
    if (intervalPosition >= end) return;
    samplesToMix = qMin(samplesToMix, end - intervalPosition);
    bool canMix = samplesToMix > 0 && (muteState == LooperLayer::Unmuted || muteState == LooperLayer::WaitingToMute);
    if (canMix) {
        float *internalChannels[] = {&(leftChannel[0]), &(rightChannel[0])};
        const uint secondChannelIndex = (outBuffer.isMono()) ? 0 : 1;
        float *bufferChannels[] = {outBuffer.getSamplesArray(0), outBuffer.getSamplesArray(secondChannelIndex)};
        uint channels = outBuffer.getChannels();

        const float mainGain = looperMainGain * gain;
        const float finalLeftGain = mainGain * leftGain;
        const float finalRightGain = mainGain * rightGain;
        float gains[] = {finalLeftGain, finalRightGain};
        // Use absolute cycle offsets so ramps span callback boundaries.
        const int flags = fades.load(std::memory_order_relaxed);
        const uint ramp = qMin(fadeFrames, qMax(1u, end / 2));
        const bool startFade = (flags & Looper::FadeIn) && intervalPosition < ramp;
        const bool endFade = (flags & Looper::FadeOut) && intervalPosition + samplesToMix > end - ramp;
        const float step = (startFade || endFade) ? 1.f / ramp : 0.f;
        float peak = 0.f;
        for (uint c = 0; c < channels; ++c) {
            for (uint s = 0; s < samplesToMix; ++s) {
                const uint offset = s + intervalPosition;
                float sample = internalChannels[c][offset] * gains[c];
                if (startFade && offset < ramp) sample *= offset * step;
                if (endFade && offset >= end - ramp) sample *= (end - 1 - offset) * step;
                bufferChannels[c][s] += sample;
                peak = qMax(peak, qAbs(sample));
            }
        }
        reportOutputPeak(peak);
    }
}

void LooperLayer::append(const SamplesBuffer &samples, uint samplesToAppend, uint startPosition)
{
    ++revision;
    if (startPosition >= leftChannel.size() || startPosition >= rightChannel.size()) return;
    const uint toAppend = qMin(uint(qMin(leftChannel.size(), rightChannel.size()) - startPosition), samplesToAppend);

    if (!toAppend) {
        qCritical() << "toAppend:" << toAppend;
        return;
    }

    const uint sizeInBytes = toAppend * sizeof(float);

    const int secondChannelIndex = samples.isMono() ? 0 : 1;
    std::memcpy(&(leftChannel[0]) + startPosition, samples.getSamplesArray(0), sizeInBytes);
    std::memcpy(&(rightChannel[0]) + startPosition, samples.getSamplesArray(secondChannelIndex), sizeInBytes);

    availableSamples = qMax(availableSamples, startPosition + toAppend);

    //Q_ASSERT(availableSamples <= leftChannel.capacity());

    // build peaks cache
    if (lastSamplesPerPeak) {
        if (lastCacheComputationSample < startPosition - lastSamplesPerPeak)
            lastCacheComputationSample = startPosition;

        while ((startPosition + samplesToAppend) - lastCacheComputationSample >= lastSamplesPerPeak && lastCacheComputationSample  < leftChannel.size()) { // enough samples to cache a new max peak?
            peaksCache.push_back(computeMaxPeak(lastCacheComputationSample, lastSamplesPerPeak));
            lastCacheComputationSample += lastSamplesPerPeak;
        }
    }
}

float LooperLayer::computeMaxPeak(uint from, uint samplesPerPeak) const
{
    float maxPeak = 0;
    uint limit = qMin(samplesPerPeak, availableSamples - from);
    for (uint i = 0; i < limit; ++i) {
        const uint offset = from + i;
        if (offset < leftChannel.size()) {
            float peak = qMax(qAbs(leftChannel[offset]), qAbs(rightChannel[offset]));
            if (peak > maxPeak) {
                maxPeak = peak;
            }
        }
    }

    return maxPeak;
}

std::vector<float> LooperLayer::getSamplesPeaks(uint samplesPerPeak)
{
    if (lastSamplesPerPeak == samplesPerPeak && !peaksCache.empty()) { // cache hit?
        return peaksCache;
    }

    // compute all peaks
    peaksCache.clear();
    if (samplesPerPeak) {
        for (uint i = 0; i < availableSamples; i += samplesPerPeak) {
            float maxPeak = computeMaxPeak(i, samplesPerPeak);
            peaksCache.push_back(maxPeak);
        }
        lastSamplesPerPeak = samplesPerPeak;
    }

    return peaksCache;
}

void LooperLayer::convertSampleRate(uint oldRate, uint newRate, uint cycleFrames)
{
    // Match a full take to the exact room boundary, including rounding.
    // Partial takes and tails retained after a tempo vote keep their duration.
    uint frames = availableSamples;
    if (frames)
        frames = frames == lastCycleLenght ? cycleFrames
            : qMax(1u, uint((quint64(frames) * newRate + oldRate / 2) / oldRate));

    SimpleResampler converter;
    for (auto channel : {&leftChannel, &rightChannel}) {
        std::vector<float> converted(qMax(frames, cycleFrames), 0.f);
        if (frames)
            converter.process(channel->data(), availableSamples, converted.data(), frames);
        channel->swap(converted);
    }
    availableSamples = frames;
    lastCycleLenght = cycleFrames;
    peaksCache.clear();
    lastSamplesPerPeak = lastCacheComputationSample = 0;
}

void LooperLayer::resize(quint32 samplesPerCycle)
{
    if (samplesPerCycle > leftChannel.size())
        leftChannel.resize(samplesPerCycle);

    if (samplesPerCycle > rightChannel.size())
        rightChannel.resize(samplesPerCycle);

    if (availableSamples && samplesPerCycle > availableSamples) { // need copy samples?
        uint initialAvailableSamples = availableSamples;
        uint totalSamplesToCopy = samplesPerCycle - initialAvailableSamples;
        while (totalSamplesToCopy > 0){
            const uint samplesToCopy = qMin(totalSamplesToCopy, initialAvailableSamples);
            const uint bytesToCopy = samplesToCopy * sizeof(float);
            std::memcpy(&(leftChannel[availableSamples]), &(leftChannel[0]), bytesToCopy);
            std::memcpy(&(rightChannel[availableSamples]), &(rightChannel[0]), bytesToCopy);
            availableSamples += samplesToCopy;
            totalSamplesToCopy -= samplesToCopy;
        }

        Q_ASSERT(availableSamples == samplesPerCycle);

        peaksCache.clear(); // invalidate peaks cache
    }
}

SamplesBuffer LooperLayer::getAllSamples() const
{
    SamplesBuffer buffer(2, availableSamples);
    uint bytesToCopy = availableSamples * sizeof(float);
    std::memcpy(buffer.getSamplesArray(0), &(leftChannel[0]), bytesToCopy);
    std::memcpy(buffer.getSamplesArray(1), &(rightChannel[0]), bytesToCopy);

    return buffer;
}

