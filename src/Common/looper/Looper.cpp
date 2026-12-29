#include "Looper.h"
#include "TempoStretch.h"
#include "audio/Resampler.h"
#include <QtConcurrent/QtConcurrentRun>
#include <QFutureWatcher>
#include "LooperStates.h"
#include "LooperLayer.h"
#include "Utils.h"

#include <QDebug>

#include <cstring>
#include <vector>
#include <QThread>

using audio::Looper;
using audio::AudioPeak;
using audio::SamplesBuffer;
using audio::LooperState;

Looper::Looper()
    : Looper(Mode::Sequence, 4) // calling overloaded constructor
{

}

Looper::Looper(Looper::Mode initialMode, quint8 maxLayers) :
    intervalLenght(0),
    intervalPosition(0),
    changed(false),
    loading(false),
    waitingToStop(false),
    activated(true),
    currentLayerIndex(0),
    focusedLayerIndex(0),
    maxLayers(maxLayers),
    mainGain(1.0),
    resetRequested(false),
    newMaxLayersRequested(0),
    state(new StoppedState()),
    mode(initialMode)
{
    // initialize
    for (int l = 0; l < MAX_LOOP_LAYERS; ++l) { // create all possible layers
        layers[l] = new LooperLayer();
    }

    Looper::Mode modes[] = {Looper::Sequence, Looper::AllLayers, Looper::SelectedLayer};
    for (Looper::Mode mode : modes) {
        modeOptions[mode].recordingOptions = getDefaultSupportedRecordingOptions(mode);
        modeOptions[mode].playingOptions = getDefaultSupportedPlayingOptions(mode);
    }
}

void Looper::waitToStopInNextInterval()
{
    auto hostLock = guardHost();
    if (isPlaying()) {
        waitingToStop = true;
    }
}

void Looper::nextMuteState(quint8 layer) // called when 'mute button' is clicked
{
    auto hostLock = guardHost();
    bool canMute = layer < maxLayers && mode == Looper::AllLayers;
    if (canMute) {
        const LooperLayer::MuteState currentState = layers[layer]->getMuteState();
        LooperLayer::MuteState newMuteState = currentState;

        switch (currentState) {
        case LooperLayer::Unmuted:
            newMuteState = isPlaying() ? LooperLayer::WaitingToMute : LooperLayer::Muted;
            break;
        case LooperLayer::Muted:
            newMuteState = isPlaying() ? LooperLayer::WaitingToUnmute : LooperLayer::Unmuted;
            break;
        case LooperLayer::WaitingToMute:
            newMuteState = LooperLayer::Muted;
            break;
        case LooperLayer::WaitingToUnmute:
            newMuteState = LooperLayer::Unmuted;
            break;
        }

        layers[layer]->setMuteState(newMuteState);
        emit layerMuteStateChanged(layer, static_cast<quint8>(newMuteState));
    }
}

void Looper::setMainGain(float gain)
{
    auto hostLock = guardHost();
    this->mainGain = gain;
}

float Looper::getLayerGain(quint8 layer) const
{
    auto hostLock = guardHost();
    if (layer < maxLayers)
        return layers[layer]->getGain();

    return 1.0;
}

float Looper::getLayerPan(quint8 layer) const
{
    auto hostLock = guardHost();
    if (layer < maxLayers)
        return layers[layer]->getPan();

    return 0.0;
}


AudioPeak Looper::getLastPeak() const
{
    auto hostLock = guardHost();
    return AudioPeak(masterPeaks[0].exchange(0.f), masterPeaks[1].exchange(0.f),
                     masterRms[0].load(), masterRms[1].load());
}

bool Looper::isFull() const
{
    auto hostLock = guardHost();
    for (uint l = 0; l < maxLayers; ++l) {
        if (!layerIsValid(l))
            return false;
    }

    return true;
}

bool Looper::isEmpty() const
{
    auto hostLock = guardHost();
    return getLastValidLayer() < 0;
}

int Looper::getLastValidLayer() const
{
    auto hostLock = guardHost();
    for (int l = maxLayers - 1; l >= 0; --l) {
        if (layerIsValid(l))
            return l;
    }

    return -1; // no valid layers, all layers are empty
}

void Looper::resetLayersContent()
{
    auto hostLock = guardHost();
    resetRequested = true;
    setChanged(false);

    for (auto &peak : masterPeaks) peak.store(0.f);
    for (auto &rms : masterRms) rms.store(0.f);
}

Looper::~Looper()
{
    // A host can unload the plug-in immediately after destroying the editor.
    // Workers only own snapshots and never wait for this thread.
    for (auto *watcher : findChildren<QFutureWatcherBase *>())
        watcher->waitForFinished();
    for (int l = 0; l < MAX_LOOP_LAYERS; ++l) {
        if (layers[l])
            delete layers[l];

        layers[l] = nullptr;
    }
}

void Looper::setLayerGain(quint8 layerIndex, float gain)
{
    auto hostLock = guardHost();
    if (layerIndex < maxLayers) {
        layers[layerIndex]->setGain(gain);
        setChanged(true);
        emit layerChanged(layerIndex);
    }
}

int Looper::layerFades(quint8 index) const
{
    return index < MAX_LOOP_LAYERS ? layers[index]->fades.load() : 0;
}

void Looper::setLayerFades(quint8 index, int flags)
{
    auto hostLock = guardHost();
    flags &= FadeIn | FadeOut;
    if (index < maxLayers && layers[index]->fades.exchange(flags) != flags)
        setChanged(true);
}

void Looper::setLayerPan(quint8 layerIndex, float pan)
{
    auto hostLock = guardHost();
    if (layerIndex < maxLayers) {
        layers[layerIndex]->setPan(pan);
        setChanged(true);
        emit layerChanged(layerIndex);
    }
}

uint Looper::getLockedLayers() const
{
    auto hostLock = guardHost();
    uint lockedLayers = 0;
    for (int l = 0; l < maxLayers; ++l) {
        if (layers[l]->isLocked())
            lockedLayers++;
    }
    return lockedLayers;
}

void Looper::incrementLockedLayer()
{
    auto hostLock = guardHost();
    quint8 nextLayer = currentLayerIndex;
    bool isRandomizing = getOption(Looper::RandomizeLayers);
    if (getLockedLayers() > 0) {
        do {
            if (isRandomizing)
                nextLayer = qrand() % maxLayers;
            else
                nextLayer = (nextLayer + 1) % maxLayers;
        }
        while(!layerIsLocked(nextLayer));
    }

    setCurrentLayer(nextLayer);
}

void Looper::incrementCurrentLayer()
{
    auto hostLock = guardHost();
    bool isPlayingLockedLayersOnly = getOption(Looper::PlayLockedLayers);
    bool isRandomizing = getOption(Looper::RandomizeLayers);

    if (isPlayingLockedLayersOnly) {
        incrementLockedLayer();
        return;
    }

    quint8 nextLayer = currentLayerIndex;
    if (isRandomizing && maxLayers > 1)
        nextLayer = qrand() % maxLayers;
    else
        nextLayer = (nextLayer + 1) % maxLayers;

    setCurrentLayer(nextLayer);
}

void Looper::appendInCurrentLayer(const SamplesBuffer &samples, uint samplesToAppend)
{
    auto hostLock = guardHost();
     layers[currentLayerIndex]->append(samples, samplesToAppend, intervalPosition);
     setChanged(true);
}

void Looper::overdubInCurrentLayer(const SamplesBuffer &samples, uint samplesToMix)
{
    auto hostLock = guardHost();
    layers[currentLayerIndex]->overdub(samples, samplesToMix, intervalPosition);
    setChanged(true);
}

void Looper::mixCurrentLayerTo(SamplesBuffer &samples, uint samplesToMix)
{
    auto hostLock = guardHost();
    mixLayer(currentLayerIndex, samples, samplesToMix);
}

bool Looper::currentLayerIsLocked() const
{
    auto hostLock = guardHost();
    return layers[currentLayerIndex]->isLocked();
}

void Looper::toggleLayerLockedState(quint8 layerIndex)
{
    auto hostLock = guardHost();
    setLayerLockedState(layerIndex, !(layers[layerIndex]->isLocked()));
}

bool Looper::canLockLayer(quint8 layer) const
{
    auto hostLock = guardHost();
    if (layer >= maxLayers)
        return false;

    return (isPlaying() || isStopped());
}

void Looper::setLayerLockedState(quint8 layerIndex, bool locked)
{
    auto hostLock = guardHost();
    if (canLockLayer(layerIndex)) {
        layers[layerIndex]->setLocked(locked);

        if (locked && focusedLayerIndex == layerIndex)
            focusedLayerIndex = -1; // clear focused layer when locking

        setChanged(true);

        emit layerChanged(layerIndex);
    }
}

bool Looper::layerIsLocked(quint8 layerIndex) const
{
    auto hostLock = guardHost();
    if (layerIndex < maxLayers)
        return layers[layerIndex]->isLocked();

    return false;
}

bool Looper::layerIsValid(quint8 layerIndex) const
{
    auto hostLock = guardHost();
    if (layerIndex < maxLayers)
        return layers[layerIndex]->isValid();

    return false;
}

void Looper::startRecording()
{
    auto hostLock = guardHost();
    if (stretching) return;
    quint8 startFrom = (focusedLayerIndex >= 0) ? focusedLayerIndex : 0;
    int firstRecordingLayer = getFirstUnlockedLayerIndex(startFrom);
    if (firstRecordingLayer >= 0) {
        setCurrentLayer(firstRecordingLayer);
        focusedLayerIndex = firstRecordingLayer;

        bool isOverdubbing = getOption(Looper::Overdub);
        if (!isOverdubbing) // avoid discard layer content if is overdubbing
            layers[currentLayerIndex]->zero();

        setState(new RecordingState(this, firstRecordingLayer));
    }
}

void Looper::toggleRecording()
{
    auto hostLock = guardHost();
    if (stretching) return;
    if (isRecording() || isWaitingToRecord()) {
        play(); // auto play when recording is finished (rec button is pressed)
    }
    else {
        quint8 startFrom = (focusedLayerIndex >= 0) ? focusedLayerIndex : currentLayerIndex;
        int firstRecordingLayer = getFirstUnlockedLayerIndex(startFrom);
        if (firstRecordingLayer >= 0) {
            setState(new WaitingToRecordState(this));
            setCurrentLayer(firstRecordingLayer);
        }
        else {
            stop();
        }
    }
}

void Looper::togglePlay()
{
    auto hostLock = guardHost();
    if (isPlaying()) {
        if (isWaitingToStopInNextInterval())
            stop();
        else
            waitToStopInNextInterval();
    }
    else {
        play();
    }
}

// Arming a recording still plays the current interval. Commit pending
// layer changes only at its boundary or when playback actually stops.
void Looper::applyPendingLayerMutes()
{
    if (mode != AllLayers) return;
    for (quint8 i = 0; i < maxLayers; ++i) {
        const auto mute = layers[i]->getMuteState();
        if (mute == LooperLayer::WaitingToMute || mute == LooperLayer::WaitingToUnmute)
            nextMuteState(i);
    }
}

void Looper::stop()
{
    auto hostLock = guardHost();
    ++tempoRequest;
    stretching = resumeAfterStretch = false;
    applyPendingLayerMutes();
    setState(new StoppedState());
    waitingToStop = false;
}

void Looper::play()
{
    auto hostLock = guardHost();
    if (stretching) return;
    setState(new PlayingState(this));

    if (mode == Looper::Sequence && focusedLayerIndex >= 0) {
        currentLayerIndex = focusedLayerIndex;
    }
}

bool Looper::canClearLayer(quint8 layer) const
{
    auto hostLock = guardHost();
    if (layer >= maxLayers)
        return false;

    return (isPlaying() || isStopped()) && !layerIsLocked(layer) && layerIsValid(layer);
}

void Looper::clearLayer(quint8 layer)
{
    auto hostLock = guardHost();
    if (canClearLayer(layer)) {
        layers[layer]->zero();
        setChanged(true);
        emit layerChanged(layer);
    }
}

void Looper::clearCurrentLayer()
{
    auto hostLock = guardHost();
    clearLayer(currentLayerIndex);
}

bool Looper::canSelectLayers() const
{
    auto hostLock = guardHost();
    if (maxLayers <= 1)
        return false;

    if (isRecording() || isWaitingToRecord()) // can't select layer while recording or waiting
        return false;

    return true;
}

void Looper::selectLayer(quint8 layerIndex)
{
    auto hostLock = guardHost();
    if (!canSelectLayers())
        return;

    if (isStopped() || isPlaying()) {

        bool canSelectLayer = true;

        // locked layers can't be focused while playing, except in SelectedLayer mode
        if (isPlaying() && layerIsLocked(layerIndex) && mode != Looper::SelectedLayer) {
            canSelectLayer = false;
        }

        if (canSelectLayer) {
            if (mode == Looper::SelectedLayer || isStopped()) {
                setCurrentLayer(layerIndex);
            }

            focusedLayerIndex = layerIndex;
        }
    }
}

void Looper::setCurrentLayer(quint8 newLayer)
{
    auto hostLock = guardHost();
    if (newLayer < maxLayers) {
        currentLayerIndex = newLayer;
        if (isRecording())
            focusedLayerIndex = newLayer;

        emit currentLayerChanged(newLayer);
    }
}

void Looper::setLayers(quint8 maxLayers, bool processChangeRequestNow)
{
    auto hostLock = guardHost();
    if (maxLayers < 1) {
        maxLayers = 1;
    }
    else if (maxLayers > MAX_LOOP_LAYERS) {
        maxLayers = MAX_LOOP_LAYERS;
    }

    newMaxLayersRequested = maxLayers; // schedule the max layer change to next process

    if (processChangeRequestNow)
        processChangeRequests();
}

int Looper::getFirstLockedLayerIndex(quint8 startingFrom) const
{
    auto hostLock = guardHost();
    quint8 testedLayers = 0;
    quint8 layer = startingFrom % maxLayers;

    while (testedLayers < maxLayers) {
        if (layers[layer]->isLocked())
            return layer;

        layer = (layer + 1) % maxLayers;
        testedLayers++;
    }

    return -1;
}

int Looper::getFirstUnlockedLayerIndex(quint8 startingFrom) const
{
    auto hostLock = guardHost();
    quint8 testedLayers = 0;
    quint8 layer = startingFrom % maxLayers;

    while (testedLayers < maxLayers) {
        if (!layers[layer]->isLocked())
            return layer;

        layer = (layer + 1) % maxLayers;
        testedLayers++;
    }

    return -1;
}

int Looper::getNextUnlockedLayerIndex() const
{
    auto hostLock = guardHost();
    return getFirstUnlockedLayerIndex((currentLayerIndex + 1) % maxLayers);
}

void Looper::setActivated(bool activated)
{
    auto hostLock = guardHost();
    if (activated != this->activated) {
        this->activated = activated;

        // stop if is deactivating and is recording or waiting to record
        if (!activated && !(isStopped() || isPlaying())) { // deactivating ?
            stop();
            intervalPosition = 0;
        }
    }
}

void Looper::addBuffer(const SamplesBuffer &samples, int law, bool postPan, bool inputMuted)
{
    auto hostLock = guardHost();
    monitorPrepared = false;
    if (!activated)
        return;

    uint samplesToProcess = qMin(samples.getFrameLenght(), intervalLenght - intervalPosition);
    if (panLaw != law) {
        panLaw = law;
        for (auto *layer : layers)
            layer->setPanContext(law, layer->isPostPan());
    }
    // A fresh take adopts the capture point. Overdubs retain the base take's
    // context because all audio in a slot shares the same playback fader.
    if ((isWaitingToRecord() || isRecording()) && currentLayerIndex < maxLayers) {
        auto *layer = layers[currentLayerIndex];
        if (!layer->getAvailableSamples())
            layer->setPanContext(law, postPan);
    }
    if (inputMuted && (isWaitingToRecord() || isRecording())) {
        loopMix.setFrameLenght(samples.getFrameLenght());
        loopMix.zero();
        if (isWaitingToRecord()) {
            // During count-in the state stores only a live monitor copy.
            state->addBuffer(loopMix, samplesToProcess);
            return;
        }
        // Recording normally monitors the just-written layer. Mix first so
        // only the existing audio (including any overdub base) is audible.
        state->mixTo(loopMix, samplesToProcess);
        monitorPrepared = true;
    }
    state->addBuffer(samples, samplesToProcess);
}

bool Looper::mixToBuffer(SamplesBuffer &samples)
{
    auto hostLock = guardHost();
    if (!activated)
        return false;

    uint samplesToProcess = qMin(samples.getFrameLenght(), intervalLenght - intervalPosition);
    const bool replacesInput = isWaitingToRecord() || isRecording();
    if (!monitorPrepared) {
        loopMix.setFrameLenght(samples.getFrameLenght());
        loopMix.zero();
        state->mixTo(loopMix, samplesToProcess);
    }
    monitorPrepared = false;
    // Run the state machine even when muted. Leave the dry input intact.
    const bool muted = masterMuted();
    if (muted) loopMix.zero();
    const auto peak = loopMix.computePeak();
    for (int c = 0; c < 2; ++c) {
        const float value = c ? peak.getRightPeak() : peak.getLeftPeak();
        float previous = masterPeaks[c].load();
        while (value > previous && !masterPeaks[c].compare_exchange_weak(previous, value)) {}
        masterRms[c].store(c ? peak.getRightRMS() : peak.getLeftRMS());
    }
    if (replacesInput && !muted) samples.zero();
    samples.add(loopMix);

    // always update intervalPosition to keep the execution in sync when 'play' is pressed
    if (intervalLenght)
        intervalPosition = (intervalPosition + samplesToProcess) % intervalLenght;

    processChangeRequests();
    return replacesInput && !muted;
}

void Looper::processChangeRequests()
{
    auto hostLock = guardHost();
    // reset requested in last process cycle?
    if (resetRequested && !isRecording()) {
        for (uint l = 0; l < maxLayers; ++l) {
            layers[l]->reset();
        }
        resetRequested = false;
        setChanged(true);
        emit layersContentErased();
    }

    // max layers change requested?
    if (newMaxLayersRequested && newMaxLayersRequested != maxLayers) {
        this->maxLayers = newMaxLayersRequested;
        newMaxLayersRequested = 0;

        if (focusedLayerIndex >= maxLayers) // focused layer is not valid in new maxLayers?
            focusedLayerIndex = -1;

        if (currentLayerIndex >= maxLayers) { // currentLayer is not valid in new maxLayers?
            if (mode == Looper::Mode::Sequence) {
                incrementCurrentLayer();
            }
            else {
                setCurrentLayer(0);
            }
        }

        setChanged(true);
        emit maxLayersChanged(maxLayers);
    }
}

void Looper::acceptTempoChanges()
{
    auto lock = guardHost();
    for (int i = 0; i < maxLayers; ++i) {
        layers[i]->stretchOrigin = 0;
        originals[i] = Original();
    }
    setChanged(false);
    emit cycleLengthChanged();
}

int Looper::stretchOrigin(int index) const
{
    auto lock = guardHost();
    if (index >= 0)
        return index < maxLayers ? layers[index]->stretchOrigin.load() : 0;
    for (int i = 0; i < maxLayers; ++i)
        if (int bpm = layers[i]->stretchOrigin.load())
            return bpm;
    return 0;
}

void Looper::changeTempo(int from, int to, int rate, uint previousFrames, QMutex *audioMutex)
{
    // Called on the UI thread after the room has selected the new interval.
    QMutexLocker audioLock(audioMutex);
    auto lock = guardHost();
    if (from <= 0 || to <= 0 || from == to || rate <= 0 || !intervalLenght)
        return;
    const bool resume = (isPlaying() && !waitingToStop) || resumeAfterStretch;
    stop();
    const uint frames = intervalLenght;
    struct Render {
        int index;
        Original source;
        std::shared_ptr<SamplesBuffer> result;
        uint takeFrames;
    };
    auto work = std::make_shared<std::vector<Render>>();
    for (int i = 0; i < maxLayers; ++i) {
        auto *layer = layers[i];
        if (!layer->isValid()) continue;
        auto &original = originals[i];
        if (!original.audio || original.revision != layer->revision) {
            // The cycle resize can already have appended repeated audio.
            const uint count = previousFrames ? qMin(previousFrames, layer->availableSamples)
                                              : layer->availableSamples;
            original.audio = std::make_shared<SamplesBuffer>(2, count);
            std::copy_n(layer->leftChannel.data(), count, original.audio->getSamplesArray(0));
            std::copy_n(layer->rightChannel.data(), count, original.audio->getSamplesArray(1));
            original.rate = rate;
            original.bpm = from;
            // An overdub on a stretched take becomes the new render source.
            // Returning to its BPM still leaves stretched audio in the mix.
            original.inheritedStretch = layer->stretchOrigin.load();
            original.revision = layer->revision;
        }
        work->push_back({i, original, {}, 0});
    }
    if (work->empty()) return;
    const auto token = ++tempoRequest;
    stretching = true;
    resumeAfterStretch = resume;
    emit stateChanged();
    auto *watcher = new QFutureWatcher<void>(this);
    connect(watcher, &QFutureWatcher<void>::finished, this, [=] {
        watcher->deleteLater();
        QMutexLocker audioLock(audioMutex);
        auto lock = guardHost();
        if (token != tempoRequest) return;
        stretching = resumeAfterStretch = false;
        bool valid = qAbs(qint64(frames) - intervalLenght) <= 1;
        for (const auto &item : *work)
            valid = valid && item.result && item.index < maxLayers &&
                    layers[item.index]->revision == item.source.revision;
        if (!valid) {
            emit stateChanged();
            return;
        }
        for (const auto &item : *work) {
            auto *layer = layers[item.index];
            // Swap the finished channels under the audio lock. Old storage
            // is released with the worker result after leaving the lock.
            layer->leftChannel.swap(item.result->samples[0]);
            layer->rightChannel.swap(item.result->samples[1]);
            // Keep the original tail when the tempo returns before BPI does.
            const bool restored = to == item.source.bpm;
            layer->availableSamples = restored ? qMax(intervalLenght, item.takeFrames) : intervalLenght;
            layer->peaksCache.clear();
            layer->lastSamplesPerPeak = layer->lastCacheComputationSample = 0;
            layer->stretchOrigin = restored || item.source.inheritedStretch
                ? item.source.inheritedStretch : item.source.bpm;
        }
        renderedBpm = to;
        setChanged(true);
        if (resume && activated) play();
        emit cycleLengthChanged();
        emit stateChanged();
    });
    watcher->setFuture(QtConcurrent::run([work, frames, rate, to] {
        for (auto &item : *work) {
            const auto &base = item.source;
            auto input = base.audio;
            if (base.rate != rate) {
                const int length = qMax(1, qRound(double(input->getFrameLenght()) * rate / base.rate));
                auto converted = std::make_shared<SamplesBuffer>(2, length);
                for (int c = 0; c < 2; ++c)
                    SimpleResampler().process(input->getSamplesArray(c), input->getFrameLenght(),
                                              converted->getSamplesArray(c), length);
                input = converted;
            }
            // BPI is independent. Repeat or truncate the pitch-preserved take.
            int length = qMax(1, qRound(double(input->getFrameLenght()) * base.bpm / to));
            if (qAbs(qint64(length) - frames) <= 1 && base.bpm != to) length = int(frames);
            auto output = stretchTempo(*input, length, rate);
            // Adjacent rounded VST3 cycles may differ by one sample.
            if (uint(length) <= frames) {
                output->setFrameLenght(frames + 1);
                for (int c = 0; c < 2; ++c) {
                    auto *samples = output->getSamplesArray(c);
                    for (uint i = length; i <= frames; ++i) samples[i] = samples[i % length];
                }
            }
            item.takeFrames = uint(length);
            if (base.bpm != to || item.takeFrames <= frames)
                for (auto &channel : output->samples) channel.resize(frames + 1);
            item.result = output;
        }
    }));
}

void Looper::convertSampleRate(uint oldRate, uint newRate, uint cycleFrames)
{
    if (newRate) setFadeRate(newRate);
    auto hostLock = guardHost();
    if (!oldRate || !newRate || oldRate == newRate || !intervalLenght)
        return;

    stop();
    if (!cycleFrames)
        cycleFrames = qMax(1u, uint((quint64(intervalLenght) * newRate + oldRate / 2) / oldRate));
    for (int i = 0; i < MAX_LOOP_LAYERS; ++i)
        layers[i]->convertSampleRate(oldRate, newRate, cycleFrames);
    intervalLenght = cycleFrames;
    intervalPosition = 0;
    emit cycleLengthChanged();
}

void Looper::prepareHostCycle(uint frames)
{
    auto hostLock = guardHost();
    // Adjacent rounded host intervals can differ by one frame. Reserve off
    // the audio thread without advancing Sequence or recording twice.
    for (int i = 0; i < MAX_LOOP_LAYERS; ++i)
        layers[i]->reserveCycle(frames + 1);
    startNewCycle(frames);
}

void Looper::startNewCycle(uint samplesInCycle)
{
    auto hostLock = guardHost();
    if (samplesInCycle != intervalLenght)
        intervalLenght = samplesInCycle;

    if (waitingToStop) {
        stop();
        waitingToStop = false;
    }

    intervalPosition = 0;

    bool isOverdubbing = getOption(Looper::Overdub);
    for (quint8 l = 0; l < MAX_LOOP_LAYERS; ++l)
        layers[l]->prepareForNewCycle(samplesInCycle, isOverdubbing);
    applyPendingLayerMutes();

    // A transition may replace state from inside this call.
    auto cycleState=state;
    cycleState->handleNewCycle(samplesInCycle);
}

void Looper::setState(LooperState *newState)
{
    auto hostLock = guardHost();
    if (state.data() != newState) {
        state.reset(newState);
        emit stateChanged();
    }
}


/**
 * @return True if we have at least one layer unlocked
 */
bool Looper::canRecord() const
{
    auto hostLock = guardHost();
    if (mode != Looper::SelectedLayer)
        return getFirstUnlockedLayerIndex() >= 0;

    return !layers[currentLayerIndex]->isLocked(); // in SELECTED_LAYER_ONLY mode we can't allow recording in selected layer if this layer is locked
}

const std::vector<float> Looper::getLayerPeaks(quint8 layerIndex, uint samplesPerPeak) const
{
    auto hostLock = guardHost();
    if (layerIndex < maxLayers) {
        LooperLayer *layer = layers[layerIndex];
        return layer->getSamplesPeaks(samplesPerPeak);
    }

    return std::vector<float>(); // empty vector
}

void Looper::setMode(Mode mode)
{
    auto hostLock = guardHost();
    if (this->mode != mode) {
        this->mode = mode;

        for (quint8 l = 0; l < maxLayers; ++l)  // reset mute state in all layers when mode is changed
            layers[l]->setMuteState(LooperLayer::Unmuted);

        setChanged(true);
        emit modeChanged();
    }
}

void Looper::mixLayer(quint8 layerIndex, SamplesBuffer &samples, uint samplesToMix)
{
    auto hostLock = guardHost();
    if (layerIndex >= maxLayers)
        return;

    LooperLayer *loopLayer = layers[layerIndex];
    samplesToMix = qMin(samplesToMix, loopLayer->getAvailableSamples());
    if (samplesToMix) {
        loopLayer->mixTo(samples, samplesToMix, intervalPosition, mainGain, fadeFrames);
    }
}

void Looper::mixAllLayers(SamplesBuffer &samples, uint samplesToMix)
{
    auto hostLock = guardHost();
    for (uint layer = 0; layer < maxLayers; ++layer)
        mixLayer(layer, samples, samplesToMix);
}

void Looper::mixLockedLayers(SamplesBuffer &samples, uint samplesToMix)
{
    auto hostLock = guardHost();
    for (uint layer = 0; layer < maxLayers; ++layer) {
        if (layerIsLocked(layer)) {
            mixLayer(layer, samples, samplesToMix);
        }
    }
}

void Looper::processBufferUsingCurrentLayerSettings(SamplesBuffer &buffer)
{
    auto hostLock = guardHost();
    float layerGain = layers[currentLayerIndex]->getGain();
    float leftGain = layers[currentLayerIndex]->getLeftGain();
    float rightGain = layers[currentLayerIndex]->getRightGain();
    buffer.applyGain(layerGain * mainGain, leftGain, rightGain, 1.0);

    // The monitored input bypasses LooperLayer::mixTo during the count-in.
    float peak = 0.f;
    for (int channel = 0; channel < buffer.getChannels(); ++channel) {
        const float *samples = buffer.getSamplesArray(channel);
        for (uint frame = 0; frame < buffer.getFrameLenght(); ++frame)
            peak = qMax(peak, qAbs(samples[frame]));
    }
    layers[currentLayerIndex]->reportOutputPeak(peak);
}

QString Looper::getModeString(Mode mode)
{
    switch (mode) {
        case Mode::Sequence:       return tr("Sequence");
        case Mode::AllLayers:      return tr("All Layers");
        case SelectedLayer:        return tr("Selected Layer");
    }

    return "Error";
}

bool Looper::isWaitingToRecord() const
{
    auto hostLock = guardHost();
    return state->isWaiting();
}

bool Looper::isPlaying() const
{
    auto hostLock = guardHost();
    return state->isPlaying();
}

bool Looper::isRecording() const
{
    auto hostLock = guardHost();
    return state->isRecording();
}

bool Looper::isStopped() const
{
    auto hostLock = guardHost();
    return state->isStopped();
}

QMap<Looper::RecordingOption, bool> Looper::getDefaultSupportedRecordingOptions(Looper::Mode mode)
{
    QMap<Looper::RecordingOption, bool> options;
    options[Looper::Overdub] = false;

    if (mode == Looper::Sequence || mode == Looper::SelectedLayer) {
        options[Looper::HearAllLayers] = false;
    }

    return options;
}

void Looper::setLoopName(const QString loopName)
{
    auto hostLock = guardHost();
    this->loopName = loopName;

    emit currentLoopNameChanged(loopName);
}

QMap<Looper::PlayingOption, bool> Looper::getDefaultSupportedPlayingOptions(Looper::Mode mode)
{
    QMap<Looper::PlayingOption, bool> options;

    if (mode == Looper::Sequence) {
        options[Looper::PlayLockedLayers] = false;
        options[Looper::RandomizeLayers] = false;
        options[Looper::PlayNonEmptyLayers] = true;
    }

    if (mode == Looper::AllLayers) {
        options[Looper::PlayLockedLayers] = false;
        options[Looper::PlayNonEmptyLayers] = true;
    }

    if (mode == Looper::SelectedLayer) {
        options[Looper::PlayLockedLayers] = false;
    }

    return options;
}

QList<SamplesBuffer> Looper::getLayersSamples(bool keepSlots) const
{
    auto hostLock = guardHost();
    QList<SamplesBuffer> layersList;
    for (uint layer = 0; layer < maxLayers; ++layer) {
        if (layerIsValid(layer)) { // not empty?
            layersList.append(layers[layer]->getAllSamples());
        } else if (keepSlots) {
            layersList.append(SamplesBuffer(2, 0));
        }
    }

    return layersList;
}

void Looper::setChanged(bool changed)
{
    auto hostLock = guardHost();
    if (!loading) {
        this->changed = changed;
    }
}

bool Looper::canSave() const
{
    auto hostLock = guardHost();
    if (stretching || (!changed && !stretchOrigin()) || isWaitingToRecord() || isRecording())
        return false;

    for (int l = 0; l < maxLayers; ++l) {
        if (layers[l]->isValid())
            return true;
    }

    return false;
}

bool Looper::layerIsPostPan(quint8 layer) const
{
    auto hostLock = guardHost();
    return layer < maxLayers && layers[layer]->isPostPan();
}

void Looper::setLayerSamples(quint8 layer, const SamplesBuffer &samples, bool postPan)
{
    auto hostLock = guardHost();
    if (layer < maxLayers) {
        originals[layer] = Original();
        layers[layer]->setSamples(samples);
        layers[layer]->setPanContext(panLaw, postPan);
    }
}
