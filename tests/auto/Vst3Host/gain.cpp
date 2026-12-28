// A deterministic VST3 fixture. Its gain depends on successful pre-activation state restore.
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/gui/iplugview.h"
#include <cstring>
#include "pluginterfaces/vst/ivstevents.h"
using namespace Steinberg;
using namespace Steinberg::Vst;

#if defined(__linux__)
static bool loaded=false;
extern "C" bool ModuleEntry(void* handle) { loaded=handle!=nullptr; return loaded; }
extern "C" bool ModuleExit() { loaded=false; return true; }
#endif

class Gain :
#if defined(__linux__)
    public Linux::ITimerHandler,
#endif
    public IComponent, public IAudioProcessor, public IEditController, public IPlugView {
    uint32 refs=1;
    bool active=false;
    bool started=false;
    float gain=0.5f;
public:
    virtual ~Gain() = default;
    IPlugFrame* hostFrame=nullptr;
    IComponentHandler* handler=nullptr;
    bool visible=false;
    tresult PLUGIN_API setComponentState(IBStream*) override {return kResultOk;}
    int32 PLUGIN_API getParameterCount() override {return 0;}
    tresult PLUGIN_API getParameterInfo(int32,ParameterInfo&) override {return kNotImplemented;}
    tresult PLUGIN_API getParamStringByValue(ParamID,ParamValue,String128) override {return kNotImplemented;}
    tresult PLUGIN_API getParamValueByString(ParamID,TChar*,ParamValue&) override {return kNotImplemented;}
    ParamValue PLUGIN_API normalizedParamToPlain(ParamID,ParamValue v) override {return v;}
    ParamValue PLUGIN_API plainParamToNormalized(ParamID,ParamValue v) override {return v;}
    ParamValue PLUGIN_API getParamNormalized(ParamID) override {return gain;}
    tresult PLUGIN_API setParamNormalized(ParamID,ParamValue) override {return kResultOk;}
    tresult PLUGIN_API setComponentHandler(IComponentHandler* h) override {handler=h;return kResultOk;}
    IPlugView* PLUGIN_API createView(FIDString) override {addRef();return this;}
    tresult PLUGIN_API isPlatformTypeSupported(FIDString type) override {
#if defined(__linux__)
        return std::strcmp(type,kPlatformTypeX11EmbedWindowID)?kResultFalse:kResultOk;
#elif defined(__APPLE__)
        return std::strcmp(type,kPlatformTypeNSView)?kResultFalse:kResultOk;
#else
        return std::strcmp(type,kPlatformTypeHWND)?kResultFalse:kResultOk;
#endif
    }
    tresult PLUGIN_API attached(void* parent,FIDString) override {
        if (!parent || !hostFrame || visible || !handler) return kResultFalse;
#if defined(__linux__)
        if (hostFrame->queryInterface(INLINE_UID_OF(Linux::IRunLoop),reinterpret_cast<void**>(&loop))!=kResultOk ||
            loop->registerTimer(this,1)!=kResultOk) return kResultFalse;
#else
        sendEdit();
#endif
        visible=true;
        ViewRect r(0,0,360,180);
        return hostFrame->resizeView(this,&r);
    }
#if defined(__linux__)
    Linux::IRunLoop* loop=nullptr;
    void PLUGIN_API onTimer() override {
        loop->unregisterTimer(this);
        loop->release();
        loop=nullptr;
        sendEdit();
    }
#endif
    void sendEdit() {
        handler->beginEdit(7); handler->performEdit(7,.75); handler->endEdit(7);
    }
    tresult PLUGIN_API removed() override {visible=false;return kResultOk;}
    tresult PLUGIN_API onWheel(float) override {return kResultFalse;}
    tresult PLUGIN_API onKeyDown(char16,int16,int16) override {return kResultFalse;}
    tresult PLUGIN_API onKeyUp(char16,int16,int16) override {return kResultFalse;}
    tresult PLUGIN_API getSize(ViewRect* r) override {*r=ViewRect(0,0,300,140);return kResultOk;}
    tresult PLUGIN_API onSize(ViewRect*) override {return kResultOk;}
    tresult PLUGIN_API onFocus(TBool) override {return kResultOk;}
    tresult PLUGIN_API setFrame(IPlugFrame* f) override {hostFrame=f;return kResultOk;}
    tresult PLUGIN_API canResize() override {return kResultFalse;}
    tresult PLUGIN_API checkSizeConstraint(ViewRect*) override {return kResultFalse;}
    uint32 PLUGIN_API addRef() override { return ++refs; }
    uint32 PLUGIN_API release() override {
        auto left=--refs;
        if (!left) delete this;
        return left;
    }
    tresult PLUGIN_API queryInterface(const TUID id,void** out) override {
        if (!std::memcmp(id,INLINE_UID_OF(IEditController),16)) {
            *out=static_cast<IEditController*>(this);addRef();return kResultOk;
        }
        if (std::memcmp(id,INLINE_UID_OF(IAudioProcessor),16)) return kNoInterface;
        *out=static_cast<IAudioProcessor*>(this); addRef(); return kResultOk;
    }
    tresult PLUGIN_API initialize(FUnknown* host) override {return host?kResultOk:kInvalidArgument;}
    tresult PLUGIN_API terminate() override {return kResultOk;}
    tresult PLUGIN_API getControllerClassId(TUID) override {return kResultFalse;}
    tresult PLUGIN_API setIoMode(IoMode) override {return kResultOk;}
    int32 PLUGIN_API getBusCount(MediaType t,BusDirection dir) override {return t==kAudio ? (dir==kInput ? 2 : 1) : 0;}
    tresult PLUGIN_API getBusInfo(MediaType,BusDirection,int32,BusInfo& b) override {
        b.channelCount=2; b.busType=kMain; return kResultOk;
    }
    tresult PLUGIN_API getRoutingInfo(RoutingInfo&,RoutingInfo&) override {return kNotImplemented;}
    tresult PLUGIN_API activateBus(MediaType,BusDirection,int32,TBool) override {return kResultOk;}
    tresult PLUGIN_API setActive(TBool state) override {active=state;return kResultOk;}
    tresult PLUGIN_API setState(IBStream* s) override {
        int32 n=0;
        return !active && s->read(&gain,sizeof(gain),&n)==kResultOk && n==sizeof(gain)?kResultOk:kResultFalse;
    }
    tresult PLUGIN_API getState(IBStream* s) override {return s->write(&gain,sizeof(gain));}
    tresult PLUGIN_API setBusArrangements(SpeakerArrangement*,int32,SpeakerArrangement*,int32) override {return kResultOk;}
    tresult PLUGIN_API getBusArrangement(BusDirection,int32,SpeakerArrangement& arr) override {
        arr=SpeakerArr::kStereo;return kResultOk;
    }
    tresult PLUGIN_API canProcessSampleSize(int32 s) override {return s==kSample32?kResultOk:kResultFalse;}
    uint32 PLUGIN_API getLatencySamples() override {return 0;}
    tresult PLUGIN_API setupProcessing(ProcessSetup& setup) override {
        return !active && setup.sampleRate>0 && setup.symbolicSampleSize==kSample32?kResultOk:kResultFalse;
    }
    tresult PLUGIN_API setProcessing(TBool value) override {started=value;return kResultOk;}
    tresult PLUGIN_API process(ProcessData& d) override {
        if (d.numInputs!=2 || d.numOutputs!=1 || d.inputs[1].numChannels!=2 ||
            !d.inputs[1].channelBuffers32 || d.inputs[1].channelBuffers32[0] ||
            d.inputs[1].channelBuffers32[1]) return kResultFalse;
        if (!started || !active || d.numSamples>4096) return kResultFalse;
        if (d.inputParameterChanges && d.inputParameterChanges->getParameterCount()) {
            auto* q=d.inputParameterChanges->getParameterData(0);
            int32 sample=0;
            ParamValue v=0;
            if (q->getParameterId()==7 && q->getPoint(0,sample,v)==kResultOk) gain=float(v);
        }
        for (int c=0;c<2;++c)
            for (int i=0;i<d.numSamples;++i)
                d.outputs[0].channelBuffers32[c][i]=gain*d.inputs[0].channelBuffers32[c][i];
        return kResultOk;
    }
    uint32 PLUGIN_API getTailSamples() override {return 0;}
};
// A second class in the same module. No audio inputs, one event input.
// Left reports note velocity, right counts note starts to detect retriggers.
class Keys final : public Gain, public IMidiMapping {
    bool enabled=false;
    float velocity=0,starts=0,volume=1;
public:
    uint32 PLUGIN_API addRef() override {return Gain::addRef();}
    uint32 PLUGIN_API release() override {return Gain::release();}
    tresult PLUGIN_API queryInterface(const TUID id,void** out) override {
        if (std::memcmp(id,INLINE_UID_OF(IMidiMapping),16)) return Gain::queryInterface(id,out);
        *out=static_cast<IMidiMapping*>(this);addRef();return kResultOk;
    }
    tresult PLUGIN_API getMidiControllerAssignment(int32 bus,int16 ch,CtrlNumber cc,ParamID& param) override {
        if (bus || ch!=2 || cc!=7) return kResultFalse;
        param=99;
        return kResultOk;
    }
    int32 PLUGIN_API getBusCount(MediaType type,BusDirection dir) override {
        return type==kAudio ? dir==kOutput : dir==kInput;
    }
    tresult PLUGIN_API activateBus(MediaType type,BusDirection dir,int32,TBool state) override {
        if (type==kEvent && dir==kInput) enabled=state;
        return kResultOk;
    }
    tresult PLUGIN_API process(ProcessData& d) override {
        if (!enabled || d.numInputs || d.inputs || !d.inputEvents) return kResultFalse;
        for (int i=0;i<d.inputEvents->getEventCount();++i) {
            Event e{};
            if (d.inputEvents->getEvent(i,e)!=kResultOk || e.sampleOffset || e.busIndex) return kResultFalse;
            if (e.type==Event::kNoteOnEvent && e.noteOn.channel==2 && e.noteOn.pitch==60) {
                velocity=e.noteOn.velocity;
                starts+=.125f;
            }
            if (e.type==Event::kNoteOffEvent && e.noteOff.channel==2 && e.noteOff.pitch==60)
                velocity=0;
        }
        if (d.inputParameterChanges->getParameterCount()) {
            auto* q=d.inputParameterChanges->getParameterData(0);
            int32 sample=0;
            ParamValue v=0;
            if (q->getParameterId()==99 && q->getPoint(0,sample,v)==kResultOk) volume=float(v);
        }
        for (int i=0;i<d.numSamples;++i) {
            d.outputs[0].channelBuffers32[0][i]=velocity*volume;
            d.outputs[0].channelBuffers32[1][i]=starts;
        }
        return kResultOk;
    }
};
class Factory final : public IPluginFactory2 {
public:
    uint32 PLUGIN_API addRef() override {return 1;}
    uint32 PLUGIN_API release() override {return 1;}
    tresult PLUGIN_API queryInterface(const TUID id,void** obj) override {
        if (std::memcmp(id,INLINE_UID_OF(IPluginFactory2),16)) return kNoInterface;
        *obj=this;return kResultOk;
    }
    tresult PLUGIN_API getFactoryInfo(PFactoryInfo* info) override {std::strcpy(info->vendor,"Test");return kResultOk;}
    int32 PLUGIN_API countClasses() override {return 2;}
    tresult PLUGIN_API getClassInfo(int32,PClassInfo*) override {return kNotImplemented;}
    tresult PLUGIN_API getClassInfo2(int32 i,PClassInfo2* info) override {
        std::memset(info->cid,i+1,16);
        std::strcpy(info->category,kVstAudioEffectClass);
        std::strcpy(info->subCategories,i?"Instrument|Synth":"Fx");
        std::strcpy(info->name,i?"Test keys":"Gain; test");
        return kResultOk;
    }
    tresult PLUGIN_API createInstance(FIDString cid,FIDString iid,void** out) override {
        if ((cid[0]!=1 && cid[0]!=2) || std::memcmp(iid,INLINE_UID_OF(IComponent),16)) return kNoInterface;
        *out=static_cast<IComponent*>(cid[0]==2?new Keys:new Gain);return kResultOk;
    }
};
extern "C" SMTG_EXPORT_SYMBOL IPluginFactory* PLUGIN_API GetPluginFactory() {
#ifdef __linux__
    if (!loaded) return nullptr;
#endif
    static Factory f;return &f;
}
