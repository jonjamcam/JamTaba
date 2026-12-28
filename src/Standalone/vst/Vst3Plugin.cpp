#include "Vst3Host.h"
#include "Vst3Plugin.h"
#include "audio/core/SamplesBuffer.h"
#include <QDialog>
#include <QGuiApplication>
#ifdef Q_OS_LINUX
#include <QSocketNotifier>
#include <QTimer>
#include <climits>
#endif
#include <QFileInfo>
#include "../../Common/vst/Vst3Module.h"
#include <QDebug>
#include <QPointer>
#include <QHash>
#include <QThread>
#include <QtEndian>

namespace vst3 {
namespace {
#ifdef Q_OS_LINUX
// VST3/X11 editors register their descriptors and timers with the host.
struct RunLoop : Linux::IRunLoop {
    JT_HOST_INTERFACE(Linux::IRunLoop)
    QObject owner;
    QMultiHash<Linux::IEventHandler*,QSocketNotifier*> sockets;
    QHash<Linux::ITimerHandler*,QTimer*> timers;

    tresult PLUGIN_API registerEventHandler(Linux::IEventHandler* h, int fd) override {
        if (!h || fd<0 || QThread::currentThread()!=owner.thread()) return kInvalidArgument;
        auto* notifier=new QSocketNotifier(fd,QSocketNotifier::Read,&owner);
        sockets.insert(h,notifier);
        QObject::connect(notifier,&QSocketNotifier::activated,&owner,[h,fd]{ h->onFDIsSet(fd); });
        return kResultOk;
    }
    tresult PLUGIN_API unregisterEventHandler(Linux::IEventHandler* h) override {
        if (QThread::currentThread()!=owner.thread() || !sockets.contains(h)) return kResultFalse;
        for (auto* notifier:sockets.values(h)) {
            notifier->setEnabled(false);
            notifier->deleteLater();
        }
        sockets.remove(h);
        return kResultOk;
    }
    tresult PLUGIN_API registerTimer(Linux::ITimerHandler* h,Linux::TimerInterval ms) override {
        if (!h || !ms || ms>INT_MAX || QThread::currentThread()!=owner.thread() || timers.contains(h))
            return kInvalidArgument;
        auto* timer=new QTimer(&owner);
        timers.insert(h,timer);
        QObject::connect(timer,&QTimer::timeout,&owner,[h]{ h->onTimer(); });
        timer->start(int(ms));
        return kResultOk;
    }
    tresult PLUGIN_API unregisterTimer(Linux::ITimerHandler* h) override {
        if (QThread::currentThread()!=owner.thread()) return kResultFalse;
        auto* timer=timers.take(h);
        if (!timer) return kResultFalse;
        timer->stop();
        timer->deleteLater();
        return kResultOk;
    }
};

template<class Base> struct WithLoop : Base {
    RunLoop loop;
    tresult PLUGIN_API queryInterface(const TUID id,void** out) override {
        if (!std::memcmp(id,INLINE_UID_OF(Linux::IRunLoop),16))
            return loop.queryInterface(id,out);
        return Base::queryInterface(id,out);
    }
};
#else
template<class Base> using WithLoop=Base;
#endif

struct Module {
    WithLoop<Host> host;
    jtmodule::Library lib;
    Ref<IPluginFactory> factory;
    static std::shared_ptr<Module> acquire(const QString& path) {
        // The same bundle may supply several classes or several instances.
        static QHash<QString,std::weak_ptr<Module>> modules;
        const auto file=jtmodule::binary(QFileInfo(path));
        if (file.isEmpty()) return {};
        auto key=QFileInfo(file).canonicalFilePath();
#ifdef Q_OS_WIN
        key=key.toCaseFolded();
#endif
        if (auto active=modules.value(key).lock()) return active;
        auto mod=std::make_shared<Module>();
        const auto get=mod->lib.open(path,file);
        if (!get) return {};
        mod->factory.reset(get());
        if (!mod->factory) return {};
        auto f3=query<IPluginFactory3>(mod->factory.get(),INLINE_UID_OF(IPluginFactory3));
        if (f3) f3->setHostContext(&mod->host);
        modules.insert(key,mod);
        return mod;
    }
};

struct Frame : IPlugFrame {
    JT_HOST_INTERFACE(IPlugFrame)
    QPointer<QDialog> window;
    Ref<IPlugView> view;
    bool resizing=false;
    tresult PLUGIN_API resizeView(IPlugView* sender,ViewRect* r) override {
        if (!window || !r || sender!=view.get() || resizing || QThread::currentThread()!=window->thread())
            return kResultFalse;
        const auto w=r->getWidth(), h=r->getHeight();
        if (w<1 || w>8192 || h<1 || h>8192) return kInvalidArgument;
        resizing=true;
        window->setFixedSize(w,h);
        sender->onSize(r);
        resizing=false;
        return kResultOk;
    }
};
}
#undef JT_HOST_INTERFACE

struct Plugin::Engine {
    enum { block=4096 };
    std::shared_ptr<Module> module;
    Handler handler;
    Changes changes;
    std::unique_ptr<MidiInput> midi;
    bool instrument=false;
    WithLoop<Frame> frame;
    Ref<IComponent> component;
    Ref<IAudioProcessor> processor;
    Ref<IEditController> controller;
    Ref<IConnectionPoint> dspLink,uiLink;
    bool initialized=false, separate=false, active=false, running=false;
    int rate=0;
    uint32 latency=0;
    float left[block]{}, right[block]{};
    ~Engine() {
        stop();
        if (controller) controller->setComponentHandler(nullptr);
        if (dspLink && uiLink) {
            dspLink->disconnect(uiLink.get());
            uiLink->disconnect(dspLink.get());
        }
        uiLink.reset(); dspLink.reset();
        if (separate) controller->terminate();
        controller.reset();
        processor.reset();
        if (initialized) component->terminate();
    }
    bool load(const QString& key) {
        const auto hex=key.left(32).toLatin1();
        const auto id=QByteArray::fromHex(hex);
        if (id.size()!=16 || id.toHex()!=hex || key.mid(32,1)!=":") return false;
        module=Module::acquire(key.mid(33));
        if (!module) return false;
        void* ptr=nullptr;
        if (module->factory->createInstance(id.constData(),INLINE_UID_OF(IComponent),&ptr)!=kResultOk || !ptr) return false;
        component.reset(static_cast<IComponent*>(ptr));
        // Re-read the selected class on restore, including multi-class bundles.
        auto factory=query<IPluginFactory2>(module->factory.get(),INLINE_UID_OF(IPluginFactory2));
        if (factory) {
            const int count=factory->countClasses();
            if (count<0 || count>4096) return false;
            for (int i=0;i<count;++i) {
                PClassInfo2 info{};
                if (factory->getClassInfo2(i,&info)!=kResultOk || std::memcmp(info.cid,id.constData(),16)) continue;
                info.subCategories[sizeof(info.subCategories)-1]=0;
                const auto tags=QByteArray(info.subCategories).split('|');
                instrument=tags.contains("Instrument") || tags.contains("Synth");
                break;
            }
        }
        component->setIoMode(kSimple);
        initialized=component->initialize(&module->host)==kResultOk;
        if (!initialized) return false;
        processor=query<IAudioProcessor>(component.get(),INLINE_UID_OF(IAudioProcessor));
        if (!processor || processor->canProcessSampleSize(kSample32)!=kResultOk) return false;
        controller=query<IEditController>(component.get(),INLINE_UID_OF(IEditController));
        if (!controller) {
            TUID cid{};
            if (component->getControllerClassId(cid)==kResultOk) {
                ptr=nullptr;
                if (module->factory->createInstance(cid,INLINE_UID_OF(IEditController),&ptr)!=kResultOk || !ptr) return false;
                controller.reset(static_cast<IEditController*>(ptr));
                separate=controller->initialize(&module->host)==kResultOk;
                if (!separate) return false;
            }
        }
        if (controller) controller->setComponentHandler(&handler);
        if (separate) {
            dspLink=query<IConnectionPoint>(component.get(),INLINE_UID_OF(IConnectionPoint));
            uiLink=query<IConnectionPoint>(controller.get(),INLINE_UID_OF(IConnectionPoint));
            if (dspLink && uiLink) {
                dspLink->connect(uiLink.get());
                uiLink->connect(dspLink.get());
            }
        }
        return true;
    }

    bool restore(const QByteArray& bytes) {
        Stream dsp,ui;
        if (!bytes.isEmpty()) {
            if (bytes.size()<8 || !bytes.startsWith("JTV1")) return false;
            const auto n=qFromLittleEndian<quint32>(bytes.constData()+4);
            if (n>Stream::limit || int(n)>bytes.size()-8 || bytes.size()-8-int(n)>Stream::limit) return false;
            dsp.bytes=bytes.mid(8,int(n));
            ui.bytes=bytes.mid(8+int(n));
            if (n && component->setState(&dsp)!=kResultOk) return false;
        } else if (controller && component->getState(&dsp)!=kResultOk) dsp.bytes.clear();
        if (controller) {
            dsp.pos=0;
            if (!dsp.bytes.isEmpty()) controller->setComponentState(&dsp);
            if (!ui.bytes.isEmpty()) controller->setState(&ui);
        }
        return true;
    }

    void stop() {
        if (running && midi) midi->reset=true;
        if (running) processor->setProcessing(false);
        running=false;
        if (active) component->setActive(false);
        active=false;
    }
    std::vector<AudioBusBuffers> inputs,outputs;
    float* inactiveChannels[64]{};
    bool prepare(int sampleRate) {
        stop();
        rate=sampleRate;
        if (rate<=0) return false;
        SpeakerArrangement in=SpeakerArr::kStereo,out=in;
        const bool noInput=component->getBusCount(kAudio,kInput)==0;
        if (noInput && !instrument) return false;
        processor->setBusArrangements(noInput?nullptr:&in,noInput?0:1,&out,1);
        for (auto direction:{kInput,kOutput}) {
            const auto count=component->getBusCount(kAudio,direction);
            if (direction==kInput && !count && instrument) {
                inputs.clear();
                continue;
            }
            SpeakerArrangement layout=0;
            if (count<1 || count>256 || processor->getBusArrangement(direction,0,layout)!=kResultOk || layout!=SpeakerArr::kStereo) return false;
            auto& buses=direction==kInput ? inputs : outputs;
            buses.assign(count,AudioBusBuffers{});
            for (int i=0;i<count;++i) {
                BusInfo bus{};
                if (component->getBusInfo(kAudio,direction,i,bus)!=kResultOk ||
                    (i==0 && (bus.busType!=kMain || bus.channelCount!=2))) return false;
                if (bus.channelCount<0 || bus.channelCount>64) return false;
                const bool enabled=i==0;
                if (component->activateBus(kAudio,direction,i,enabled)!=kResultOk &&
                    bool(bus.flags & BusInfo::kDefaultActive)!=enabled) return false;
                // Inactive buses still require a channel array with null sample pointers.
                buses[i].numChannels=bus.channelCount;
                buses[i].channelBuffers32=inactiveChannels;
            }
        }
        for (auto direction:{kInput,kOutput}) {
            const int count=component->getBusCount(kEvent,direction);
            if (count<0 || count>256 || (instrument && direction==kInput && !count)) return false;
            for (int i=0;i<count;++i) {
                const bool enable=instrument && direction==kInput && i==0;
                if (component->activateBus(kEvent,direction,i,enable)!=kResultOk && enable) {
                    BusInfo bus{};
                    if (component->getBusInfo(kEvent,direction,i,bus)!=kResultOk ||
                        !(bus.flags & BusInfo::kDefaultActive)) return false;
                }
            }
            if (instrument && direction==kInput && count) {
                if (!midi) midi.reset(new MidiInput);
                midi->mapControls(controller.get());
            }
        }
        ProcessSetup setup{kRealtime,kSample32,block,double(rate)};
        if (processor->setupProcessing(setup)!=kResultOk || component->setActive(true)!=kResultOk) return false;
        active=true;
        const auto result=processor->setProcessing(true);
        running=result==kResultOk || result==kNotImplemented;
        latency=processor->getLatencySamples();
        return running;
    }
};

Plugin::Plugin(const audio::PluginDescriptor& d):audio::Plugin(d),engine(new Engine) {}
Plugin::~Plugin() { closeEditor(); }
Plugin* Plugin::create(const audio::PluginDescriptor& d,int rate,const QByteArray& state) {
    std::unique_ptr<Plugin> plugin(new Plugin(d));
    auto& e=*plugin->engine;
    if (!e.load(d.getPath()) || !e.restore(state) || !e.prepare(rate)) return nullptr;
    if (e.latency) qWarning()<<"VST3 latency (samples)"<<d.getName()<<e.latency;
    return plugin.release();
}
bool Plugin::isVirtualInstrument() const { return engine->instrument; }
void Plugin::setBypass(bool state) {
    if (state && engine->midi) engine->midi->reset=true;
    audio::Plugin::setBypass(state);
}
void Plugin::start() { resume(); }
void Plugin::resume() { if (!engine->running) engine->prepare(engine->rate); }
void Plugin::suspend() { engine->stop(); }
void Plugin::setSampleRate(int rate) {
    if (engine->rate!=rate && !engine->prepare(rate)) qWarning()<<"VST3 sample rate rejected"<<rate;
}

void Plugin::process(const audio::SamplesBuffer& input,audio::SamplesBuffer& output,
                     std::vector<midi::MidiMessage>& messages) {
    auto& e=*engine;
    if (!e.running || input.getChannels()!=2 || output.getChannels()!=2) return;
    const auto length=qMin(input.getFrameLenght(),output.getFrameLenght());
    for (unsigned pos=0; pos<length; pos+=Engine::block) {
        const int frames=int(qMin<unsigned>(Engine::block,length-pos));
        float* src[]={input.getSamplesArray(0)+pos,input.getSamplesArray(1)+pos};
        float* dst[]={e.left,e.right};
        std::fill_n(e.left,frames,0.f);
        std::fill_n(e.right,frames,0.f);
        if (!e.inputs.empty()) {
            e.inputs.front().silenceFlags=0;
            e.inputs.front().channelBuffers32=src;
        }
        auto& outs=e.outputs.front();
        outs.silenceFlags=0;
        outs.channelBuffers32=dst;
        e.handler.drain(e.changes);
        ProcessData data;
        data.processMode=kRealtime; data.symbolicSampleSize=kSample32;
        data.numSamples=frames; data.numInputs=int32(e.inputs.size()); data.numOutputs=int32(e.outputs.size());
        if (e.midi) {
            e.midi->count=0;
            if (!pos) e.midi->read(messages,e.changes);
            data.inputEvents=e.midi.get();
        }
        data.inputs=e.inputs.empty()?nullptr:e.inputs.data(); data.outputs=e.outputs.data(); data.inputParameterChanges=&e.changes;
        if (e.processor->process(data)!=kResultOk) continue;
        for (int ch=0;ch<2;++ch) {
            auto* samples=output.getSamplesArray(ch)+pos;
            if (e.instrument && e.inputs.empty()) {
                if (!(outs.silenceFlags & (1u<<ch)))
                    for (int i=0;i<frames;++i) samples[i]+=dst[ch][i];
            } else if (outs.silenceFlags & (1u<<ch)) std::fill_n(samples,frames,0.f);
            else std::copy_n(dst[ch],frames,samples);
        }
    }
}

QByteArray Plugin::getSerializedData() const {
    Stream dsp,ui;
    if (engine->component->getState(&dsp)!=kResultOk || dsp.failed) return {};
    if (engine->separate && (engine->controller->getState(&ui)!=kResultOk || ui.failed)) ui.bytes.clear();
    QByteArray result("JTV1");
    const quint32 n=qToLittleEndian<quint32>(dsp.bytes.size());
    result.append(reinterpret_cast<const char*>(&n),4);
    return result+dsp.bytes+ui.bytes;
}
void Plugin::restoreFromSerializedData(const QByteArray& bytes) {
    if (!engine->active) engine->restore(bytes);
}
void Plugin::openEditor(const QPoint& center) {
    auto& frame=engine->frame;
    if (editorWindow) { editorWindow->raise(); editorWindow->activateWindow(); return; }
    if (!engine->controller) return;
#ifdef Q_OS_MAC
    const auto platform=kPlatformTypeNSView;
#elif defined(Q_OS_LINUX)
    const auto platform=kPlatformTypeX11EmbedWindowID;
    if (QGuiApplication::platformName().startsWith("wayland")) {
        qWarning()<<"VST3 editors require the Qt xcb platform";
        return;
    }
#else
    const auto platform=kPlatformTypeHWND;
#endif
    frame.view.reset(engine->controller->createView(ViewType::kEditor));
    if (!frame.view || frame.view->isPlatformTypeSupported(platform)!=kResultOk) {
        frame.view.reset(); return;
    }
    editorWindow=new QDialog;
    editorWindow->setWindowTitle(getName());
    frame.window=editorWindow;
    frame.view->setFrame(&frame);
    ViewRect size;
    if (frame.view->getSize(&size)==kResultOk) frame.resizeView(frame.view.get(),&size);
    if (frame.view->attached(reinterpret_cast<void*>(editorWindow->winId()),platform)!=kResultOk) {
        frame.view->setFrame(nullptr);
        frame.view.reset();
        audio::Plugin::closeEditor();
        return;
    }
    connect(editorWindow,&QDialog::finished,this,[this]{closeEditor();});
    editorWindow->move(center-editorWindow->rect().center());
    editorWindow->show();
}
void Plugin::closeEditor() {
    auto& frame=engine->frame;
    if (frame.view) {
        frame.view->removed();
        frame.view->setFrame(nullptr);
        frame.view.reset();
    }
    frame.window.clear();
    audio::Plugin::closeEditor();
}
void Plugin::updateGui() {
    auto& e=*engine;
    const auto flags=e.handler.restart.exchange(0);
    if ((flags & kMidiCCAssignmentChanged) && e.midi) e.midi->mapControls(e.controller.get());
    if (flags & kLatencyChanged) {
        e.latency=e.processor->getLatencySamples();
        qWarning()<<"VST3 latency changed (samples)"<<name<<e.latency;
    }
    if ((flags & kParamValuesChanged) && e.controller) {
        for (int i=0;i<e.controller->getParameterCount();++i) {
            ParameterInfo param{};
            if (e.controller->getParameterInfo(i,param)==kResultOk)
                e.handler.performEdit(param.id,e.controller->getParamNormalized(param.id));
        }
    }
}
}
