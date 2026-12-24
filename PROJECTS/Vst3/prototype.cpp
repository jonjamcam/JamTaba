#include "pluginterfaces/base/ibstream.h"
#include "public.sdk/source/vst/vstaudioeffect.h"
#include "public.sdk/source/vst/vsteditcontroller.h"
#include "public.sdk/source/main/pluginfactory.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include <cmath>
#include <cstring>
#include "public.sdk/source/common/pluginview.h"
#include "pluginterfaces/base/keycodes.h"
#include "host_view.h"
#include <thread>
#include <memory>
#include "SamplesBuffer.h"
#include "AudioMixer.h"
#include "AudioNode.h"
#include "looper/Looper.h"
#include <atomic>
#include <mutex>
#include <cwchar>
extern "C" void* createInactiveJamTabaBridge();
extern "C" void destroyInactiveJamTabaBridge(void*);
extern "C" void applyFallbackMaster(void*, audio::SamplesBuffer*, int);
extern "C" void applyLocalFader(void*, audio::SamplesBuffer*, int);
extern "C" void restoreLocalFader(void*, int);
using namespace Steinberg;
using namespace Steinberg::Vst;
namespace {
const FUID processorId(0xC17A4B20, 0xAD63491E, 0xBFC2A835, 0x1E72D906);
const FUID controllerId(0xA721F93C, 0x4C164DB2, 0x93F801AE, 0x6B2D5710);
extern "C" void* openDiagnosticSession(int, void*);
static std::atomic<int> observedRate{44100}, observedBlock{0}, observedCapacity{0};
static std::atomic<unsigned> originalBlocks{0}, fallbackBlocks{0};
extern "C" void closeDiagnosticSession(void*);
extern "C" void noteSessionResume(void*);
extern "C" bool processDiagnosticAudio(void*, const audio::SamplesBuffer*, audio::SamplesBuffer*, audio::SamplesBuffer*, audio::SamplesBuffer*, bool, int, double, double, double, bool, bool, bool);
extern "C" void* createQtEditorProbe(HostView, const wchar_t*);
extern "C" void destroyQtEditorProbe(void*);
extern "C" void* createOriginalWindowPreview(HostView, int, int);
extern "C" void resizeOriginalWindowPreview(void*, int, int);
extern "C" void originalEditorSize(int*, int*);
extern "C" void hideOriginalWindowPreview(void*);
extern "C" bool usernameKey(void*, unsigned, int, bool, bool);
extern "C" void finishUsernameEdit(void*);
class DiagnosticView final : public CPluginView {
    void* editorHandle = nullptr;
    void* qtWidget = nullptr;
#ifdef _WIN32
    HostView child = nullptr;
#endif
public:
    tresult PLUGIN_API onKeyDown(char16 key, int16 code, int16 modifiers) override {
        if (!editorHandle || (modifiers & (kAlternateKey | kControlKey))) return kResultFalse;
        int vk = 0;
        switch (code) {
            case KEY_BACK: vk = VK_BACK; break;
            case KEY_ENTER: case KEY_RETURN: vk = VK_RETURN; break;
            case KEY_DELETE: vk = VK_DELETE; break;
            case KEY_LEFT: vk = VK_LEFT; break;
            case KEY_RIGHT: vk = VK_RIGHT; break;
            case KEY_HOME: vk = VK_HOME; break;
            case KEY_END: vk = VK_END; break;
            case KEY_ESCAPE: vk = VK_ESCAPE; break;
            case KEY_SPACE: key = ' '; break;
            default: break;
        }
        if (key == 8) vk = VK_BACK;
        if (key == 13) vk = VK_RETURN;
        if (key == 127) vk = VK_DELETE;
        return usernameKey(editorHandle, key, vk, (modifiers & kShiftKey) != 0,
                           (modifiers & kCommandKey) != 0) ? kResultTrue : kResultFalse;
    }
    tresult PLUGIN_API onFocus(TBool state) override {
        if (!state && editorHandle) finishUsernameEdit(editorHandle);
        return CPluginView::onFocus(state);
    }
    tresult PLUGIN_API canResize() override { return kResultTrue; }
    tresult PLUGIN_API checkSizeConstraint(ViewRect* size) override {
        if (!size) return kInvalidArgument;
        if (size->getWidth() < 990) size->right = size->left + 990;
        if (size->getHeight() < 600) size->bottom = size->top + 600;
        return kResultTrue;
    }
    tresult PLUGIN_API onSize(ViewRect* size) override {
        if (!size || size->getWidth() <= 0 || size->getHeight() <= 0)
            return kInvalidArgument;
        rect = *size;
        if (editorHandle)
            resizeOriginalWindowPreview(editorHandle, rect.getWidth(), rect.getHeight());
        return kResultTrue;
    }
    DiagnosticView() : CPluginView() {
        int width = 990, height = 600;
        originalEditorSize(&width, &height);
        rect = ViewRect(0,0,width,height);
    }
    ~DiagnosticView() override { if (editorHandle) hideOriginalWindowPreview(editorHandle); if (qtWidget) destroyQtEditorProbe(qtWidget);
#ifdef _WIN32
        if (child) DestroyWindow(child);
#endif
    }
    tresult PLUGIN_API isPlatformTypeSupported(FIDString type) override {
#ifdef _WIN32
        const auto platform = kPlatformTypeHWND;
#else
        const auto platform = kPlatformTypeNSView;
#endif
        return type && std::strcmp(type,platform)==0 ? kResultTrue : kResultFalse;
    }
    tresult PLUGIN_API attached(void* parent, FIDString type) override {
#ifdef _WIN32
        if (child) return kResultFalse;
#endif
        if (!parent || qtWidget || editorHandle || isPlatformTypeSupported(type)!=kResultTrue) return kResultFalse;

        editorHandle = createOriginalWindowPreview(static_cast<HostView>(parent), rect.getWidth(), rect.getHeight());
        if (editorHandle) return CPluginView::attached(parent,type);
#ifdef _WIN32
        wchar_t status[256];
        std::swprintf(status,256,L"V1.2 Build 64: %d Hz | block %d / %d\n%ls\nPrevious blocks: original %u / fallback %u", observedRate.load(), observedBlock.load(), observedCapacity.load(), originalBlocks.load()?L"Original controller processed audio":L"Awaiting original audio",originalBlocks.load(),fallbackBlocks.load());
        qtWidget = createQtEditorProbe(static_cast<HostView>(parent),status);
        if (qtWidget) return CPluginView::attached(parent,type);
        child = CreateWindowExW(0,L"STATIC",status,WS_CHILD|WS_VISIBLE|SS_CENTER,0,0,420,100,static_cast<HostView>(parent),nullptr,GetModuleHandleW(nullptr),nullptr);
        if (!child) return kResultFalse;
#else
        return kResultFalse;
#endif
        return CPluginView::attached(parent,type);
    }
    tresult PLUGIN_API removed() override {
        if (editorHandle) { hideOriginalWindowPreview(editorHandle); editorHandle=nullptr; }
        if (qtWidget) { destroyQtEditorProbe(qtWidget); qtWidget=nullptr; }
#ifdef _WIN32
        if (child) { DestroyWindow(child); child=nullptr; }
#endif
        return CPluginView::removed();
    }
};
class PrototypeController final : public EditController {
public:
    IPlugView* PLUGIN_API createView(FIDString name) override { return name && std::strcmp(name,ViewType::kEditor)==0 ? new DiagnosticView : nullptr; }
    static FUnknown* create(void*) { return static_cast<IEditController*>(new PrototypeController); }
};
// Temporary host input adapter; original LocalInputNode needs MainController.
class HostInputNode final : public audio::AudioNode {
    audio::Looper looper;
protected:
    // Match the original LocalInputNode pre/post-fader looper hooks.
    void preFaderProcess(audio::SamplesBuffer& out) override { looper.addBuffer(out); }
    void postFaderProcess(audio::SamplesBuffer& out) override { looper.mixToBuffer(out); }
public:
    explicit HostInputNode(int capacity) {
        internalInputBuffer.setFrameLenght(capacity);
        internalOutputBuffer.setFrameLenght(capacity);
    }
    void processReplacing(const audio::SamplesBuffer& in, audio::SamplesBuffer& out,
                          int rate, std::vector<midi::MidiMessage>& midi) override {
        internalInputBuffer.setFrameLenght(out.getFrameLenght());
        internalInputBuffer.set(in);
        AudioNode::processReplacing(in, out, rate, midi);
    }
};
class Prototype final : public AudioEffect {
    // Legacy mixer has shared static processing state; only one active mixer.
    // Only lifecycle callbacks take this lock. process() never waits for it.
    static std::mutex lifecycle;
    static Prototype* owner;
    bool active = false;
    std::thread::id sessionThread;
    void* originalBridge = nullptr;
    void* session = nullptr;
    std::unique_ptr<HostInputNode> hostInput;
    std::unique_ptr<audio::AudioMixer> mixer;
    int rate = 44100;
    std::unique_ptr<audio::SamplesBuffer> inputBuffer, auxBuffer, outputBuffer, cueBuffer;
    int32 capacity = 0;
public:
    uint32 PLUGIN_API getProcessContextRequirements() override {
        return IProcessContextRequirements::kNeedTempo | IProcessContextRequirements::kNeedProjectTimeMusic |
               IProcessContextRequirements::kNeedTransportState | IProcessContextRequirements::kNeedBarPositionMusic;
    }
    Prototype() { setControllerClass(controllerId); originalBridge = createInactiveJamTabaBridge(); }
    ~Prototype() override {
        {
            std::lock_guard<std::mutex> lock(lifecycle);
            releaseMixer();
        }
        destroyInactiveJamTabaBridge(originalBridge);
    }
    tresult PLUGIN_API terminate() override {
        {
            std::lock_guard<std::mutex> lock(lifecycle);
            releaseMixer();
        }
        return AudioEffect::terminate();
    }
private:
    // Called under lifecycle. A suspended instance yields to the next owner.
    void releaseMixer() {
        active = false;
        if (session) { closeDiagnosticSession(session); session=nullptr; }
        mixer.reset();
        hostInput.reset();
        sessionThread = {};
        if (owner == this) owner = nullptr;
    }
public:
    tresult PLUGIN_API setActive(TBool state) override {
        std::unique_lock<std::mutex> lock(lifecycle, std::try_to_lock);
        if (!lock.owns_lock()) return kResultFalse;
        if (state && owner && owner != this) {
            if (owner->active || owner->sessionThread != std::this_thread::get_id())
                return kResultFalse;
            owner->releaseMixer();
        }
        if (state && owner == this && sessionThread != std::this_thread::get_id())
            return kResultFalse;
        const auto result = AudioEffect::setActive(state);
        if (result != kResultOk) {
            releaseMixer();
            return result;
        }
        if (!state) {
            // REAPER may immediately reactivate on Play. Keep Qt and the controller
            // together until incompatible setup, handoff, or final teardown.
            active = false;
            if (!session) releaseMixer();
            return result;
        }
        if (!owner) {
            owner = this;
            sessionThread = std::this_thread::get_id();
            hostInput.reset(new HostInputNode(capacity));
            mixer.reset(new audio::AudioMixer(rate));
            mixer->addNode(hostInput.get());
        }
        if (!session) session = openDiagnosticSession(rate, originalBridge);
        else if (!active) noteSessionResume(session);
        active = true;
        return result;
    }
    static FUnknown* create(void*) { return static_cast<IAudioProcessor*>(new Prototype); }
    tresult PLUGIN_API initialize(FUnknown* context) override {
        auto result = AudioEffect::initialize(context);
        if (result != kResultOk) return result;
        addAudioInput(STR16("Stereo In"), SpeakerArr::kStereo);
        addAudioInput(STR16("Inputs 3/4"), SpeakerArr::kStereo, BusTypes::kAux, BusInfo::kDefaultActive);
        addAudioOutput(STR16("Stereo Out"), SpeakerArr::kStereo);
        addAudioOutput(STR16("Metronome / Looper 3/4"), SpeakerArr::kStereo, BusTypes::kAux, BusInfo::kDefaultActive);
        return kResultOk;
    }
    tresult PLUGIN_API setBusArrangements(SpeakerArrangement* in, int32 ni, SpeakerArrangement* out, int32 no) override {
        if (!in || !out || ni!=2 || no!=2 || in[0]!=SpeakerArr::kStereo ||
            in[1]!=SpeakerArr::kStereo || out[0]!=SpeakerArr::kStereo || out[1]!=SpeakerArr::kStereo) return kResultFalse;
        return AudioEffect::setBusArrangements(in, ni, out, no);
    }
    tresult PLUGIN_API canProcessSampleSize(int32 size) override {
        return size == kSample32 ? kResultTrue : kResultFalse;
    }
    tresult PLUGIN_API setupProcessing(ProcessSetup& setup) override {
        if (setup.maxSamplesPerBlock <= 0) return kInvalidArgument;
        std::lock_guard<std::mutex> lock(lifecycle);
        const bool changed = capacity != setup.maxSamplesPerBlock ||
                             rate != static_cast<int>(setup.sampleRate);
        if (changed && owner == this && (active || sessionThread != std::this_thread::get_id()))
            return kResultFalse;
        auto result = AudioEffect::setupProcessing(setup);
        if (result != kResultOk) return result;
        if (!changed && inputBuffer && auxBuffer && outputBuffer && cueBuffer) return kResultOk;
        if (owner == this) releaseMixer();
        capacity = setup.maxSamplesPerBlock;
        rate = static_cast<int>(setup.sampleRate);
        observedRate.store(rate); observedCapacity.store(capacity);
        inputBuffer.reset(new audio::SamplesBuffer(2, capacity));
        auxBuffer.reset(new audio::SamplesBuffer(2, capacity));
        outputBuffer.reset(new audio::SamplesBuffer(2, capacity));
        cueBuffer.reset(new audio::SamplesBuffer(2, capacity));
        return kResultOk;
    }
    // The shared fader is no longer serialized into new projects.
    tresult PLUGIN_API setState(IBStream* stream) override {
        if (!stream) return kInvalidArgument;
        unsigned char data[5] = {};
        int32 bytes = 0;
        stream->read(data, 5, &bytes);
        // Pre-09 processors had no fader chunk.
        if (!bytes) return kResultOk;
        if (bytes != 5 || std::memcmp(data, "JTF", 3) || data[3] != 1 || data[4] > 129)
            return kResultFalse;
        restoreLocalFader(originalBridge, data[4]);
        return kResultOk;
    }
    tresult PLUGIN_API process(ProcessData& data) override {
        if (data.numSamples <= 0 || data.numOutputs == 0) return kResultOk;
        if (data.symbolicSampleSize != kSample32) return kResultFalse;
        if (!data.outputs || !cueBuffer || !auxBuffer || !inputBuffer || !outputBuffer || data.numSamples > capacity) return kResultFalse;
        auto& out = data.outputs[0];
        if (out.numChannels > 2 || (out.numChannels > 0 && !out.channelBuffers32)) return kResultFalse;
        inputBuffer->setFrameLenght(data.numSamples);
        auxBuffer->setFrameLenght(data.numSamples);
        outputBuffer->setFrameLenght(data.numSamples);
        cueBuffer->setFrameLenght(data.numSamples);
        cueBuffer->zero();
        // A disconnected or silent auxiliary bus must never reuse samples from
        // the preceding block or leak the main stereo pair into the second send.
        for(int32 index=0;index<2;++index){
            auto* buffer=index?auxBuffer.get():inputBuffer.get();
            buffer->zero();
            if (!data.inputs || index>=data.numInputs) continue;
            const auto& bus=data.inputs[index];
            if(!bus.channelBuffers32)continue;
            for(int32 c=0;c<2 && c<bus.numChannels;++c){
                if((bus.silenceFlags & (uint64(1)<<c)) || !bus.channelBuffers32[c])continue;
                std::memcpy(buffer->getSamplesArray(c),bus.channelBuffers32[c],data.numSamples*sizeof(float));
            }
        }
        outputBuffer->zero();
        if (!active || !mixer) return kResultFalse;
        const std::vector<midi::MidiMessage> emptyMidi;
        // Scale the instance's private stereo copy once, including fallback blocks.

        observedBlock.store(data.numSamples);
        const auto* context=data.processContext;
        const bool running=context && (context->state & ProcessContext::kPlaying);
        const double bpm=context && (context->state & ProcessContext::kTempoValid) &&
            std::isfinite(context->tempo) && context->tempo>0 && context->tempo<10000 ? context->tempo : 0.;
        const bool hasMusic=context && (context->state & ProcessContext::kProjectTimeMusicValid) &&
            std::isfinite(context->projectTimeMusic);
        const double ppq=hasMusic?context->projectTimeMusic:0.;
        const double barBeat=hasMusic && (context->state & ProcessContext::kBarPositionValid) &&
            std::abs(ppq-context->barPositionMusic)<64.?ppq-context->barPositionMusic:0.;
        // Some hosts provide inactive output buffers aliased to the main pair.
        const auto usableCueChannel = [&out](const float* channel) {
            return channel && (out.numChannels < 1 || channel != out.channelBuffers32[0]) &&
                   (out.numChannels < 2 || channel != out.channelBuffers32[1]);
        };
        auto** pair = data.numOutputs > 1 && data.outputs[1].numChannels >= 2
            ? data.outputs[1].channelBuffers32 : nullptr;
        const bool hasCue = pair && pair[0] != pair[1] &&
            usableCueChannel(pair[0]) && usableCueChannel(pair[1]);
        if (!session || !processDiagnosticAudio(session, auxBuffer.get(), inputBuffer.get(), outputBuffer.get(), cueBuffer.get(), hasCue, rate,
                                                bpm,ppq,barBeat,hasMusic,running,data.processMode==kOffline)) {
            fallbackBlocks.fetch_add(1, std::memory_order_relaxed);
            applyLocalFader(originalBridge, inputBuffer.get(), rate);
            mixer->process(*inputBuffer, *outputBuffer, rate, emptyMidi);
            applyFallbackMaster(originalBridge, outputBuffer.get(), rate);
        } else originalBlocks.fetch_add(1, std::memory_order_relaxed);
        out.silenceFlags = 0;
        for (int32 c = 0; c < out.numChannels; ++c) {
            if (out.channelBuffers32[c])
                std::memcpy(out.channelBuffers32[c], outputBuffer->getSamplesArray(c), data.numSamples * sizeof(float));
            // Remote channels may play while the input bus is silent.
        }
        // Copy only after reading both inputs, including in-place host buffers.
        if (data.numOutputs > 1) {
            auto& cue = data.outputs[1];
            cue.silenceFlags = 3;
            for (int32 c=0; cue.channelBuffers32 && c<cue.numChannels && c<2; ++c) {
                auto* dst = cue.channelBuffers32[c];
                if (!usableCueChannel(dst)) continue;
                const auto* src = cueBuffer->getSamplesArray(c);
                std::memcpy(dst, src, data.numSamples * sizeof(float));
                for (int32 i=0; i<data.numSamples; ++i) {
                    if (src[i]!=0.f) {
                        cue.silenceFlags &= ~(uint64(1)<<c);
                        break;
                    }
                }
            }
        }
        return kResultOk;
    }
};
std::mutex Prototype::lifecycle;
Prototype* Prototype::owner = nullptr;
}
BEGIN_FACTORY_DEF("JamTaba Revival", "https://github.com/jonjamcam/JamTaba/tree/revival-build-64", "")
DEF_CLASS2(INLINE_UID_FROM_FUID(processorId), PClassInfo::kManyInstances, kVstAudioEffectClass,
"JamTaba Revival V1.2 Build 64", Vst::kDistributable, "Fx", "1.2.64.0", kVstVersionString, Prototype::create)
DEF_CLASS2(INLINE_UID_FROM_FUID(controllerId), PClassInfo::kManyInstances, kVstComponentControllerClass,
"JamTaba Revival Controller", 0, "", "1.2.64.0", kVstVersionString, PrototypeController::create)
END_FACTORY
