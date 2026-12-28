#pragma once
#include "pluginterfaces/base/ibstream.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivsthostapplication.h"
#include "pluginterfaces/vst/ivstmessage.h"
#include "pluginterfaces/vst/ivstparameterchanges.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "midi/MidiMessage.h"
#include <bitset>
#include <QByteArray>
#include <algorithm>
#include <atomic>
#include <cstring>
#include <memory>

namespace vst3 {
using namespace Steinberg;
using namespace Steinberg::Vst;

template<class T> struct Drop { void operator()(T* p) const { p->release(); } };
template<class T> using Ref = std::unique_ptr<T,Drop<T>>;
template<class T> Ref<T> query(FUnknown* object, const TUID iid) {
    void* ptr=nullptr;
    if (object && object->queryInterface(iid,&ptr)==kResultOk) return Ref<T>(static_cast<T*>(ptr));
    return {};
}

// Owned by the host for the entire period in which the plug-in may use them.
#define JT_HOST_INTERFACE(Type) \
    uint32 PLUGIN_API addRef() override { return 1; } \
    uint32 PLUGIN_API release() override { return 1; } \
    tresult PLUGIN_API queryInterface(const TUID id,void** out) override { \
        *out=nullptr; \
        if (std::memcmp(id,INLINE_UID_OF(Type),16) && std::memcmp(id,INLINE_UID_OF(FUnknown),16)) return kNoInterface; \
        *out=static_cast<Type*>(this); return kResultOk; \
    }

struct Host : IHostApplication {
    JT_HOST_INTERFACE(IHostApplication)
    tresult PLUGIN_API getName(String128 out) override {
        const char name[]="JamTaba Revival";
        std::copy(name,name+sizeof(name),out);
        return kResultOk;
    }
    tresult PLUGIN_API createInstance(TUID,TUID,void** out) override { *out=nullptr; return kNoInterface; }
};

struct Stream : IBStream {
    JT_HOST_INTERFACE(IBStream)
    static constexpr int limit=16*1024*1024;
    QByteArray bytes;
    int pos=0;
    bool failed=false;
    tresult PLUGIN_API read(void* dest,int32 n,int32* done) override {
        if (done) *done=0;
        if (n<0 || !dest) return kInvalidArgument;
        const int count=qBound(0,bytes.size()-pos,int(n));
        if (count) std::memcpy(dest,bytes.constData()+pos,count);
        pos+=count;
        if (done) *done=count;
        return count || !n ? kResultOk:kResultFalse;
    }
    tresult PLUGIN_API write(void* src,int32 n,int32* done) override {
        if (done) *done=0;
        if (!src || n<0 || n>limit-pos) { failed=true; return kInvalidArgument; }
        if (pos>bytes.size()) bytes.append(QByteArray(pos-bytes.size(),0));
        if (pos+n>bytes.size()) bytes.resize(pos+n);
        std::memcpy(bytes.data()+pos,src,n);
        pos+=n;
        if (done) *done=n;
        return kResultOk;
    }
    tresult PLUGIN_API seek(int64 delta,int32 mode,int64* result) override {
        if (mode<0 || mode>2 || delta < -limit || delta>limit) return kInvalidArgument;
        const auto next=delta+(mode==kIBSeekSet?0:mode==kIBSeekCur?pos:bytes.size());
        if (next<0 || next>limit) return kInvalidArgument;
        pos=int(next);
        return tell(result);
    }
    tresult PLUGIN_API tell(int64* out) override { if (out) *out=pos; return kResultOk; }
};

struct Point : IParamValueQueue {
    JT_HOST_INTERFACE(IParamValueQueue)
    ParamID id=0;
    ParamValue value=0;
    int32 offset=0;
    ParamID PLUGIN_API getParameterId() override { return id; }
    int32 PLUGIN_API getPointCount() override { return 1; }
    tresult PLUGIN_API getPoint(int32 i,int32& sample,ParamValue& v) override {
        if (i) return kInvalidArgument;
        sample=offset; v=value; return kResultOk;
    }
    tresult PLUGIN_API addPoint(int32 sample,ParamValue v,int32& index) override {
        offset=sample; value=v; index=0; return kResultOk;
    }
};

// Coalesce UI edits by ID at the start of each audio block.
struct Changes : IParameterChanges {
    JT_HOST_INTERFACE(IParameterChanges)
    Point points[256];
    int32 count=0;
    int32 PLUGIN_API getParameterCount() override { return count; }
    IParamValueQueue* PLUGIN_API getParameterData(int32 i) override {
        return i>=0 && i<count ? &points[i] : nullptr;
    }
    IParamValueQueue* PLUGIN_API addParameterData(const ParamID& id,int32& i) override {
        for (i=0;i<count;++i) if (points[i].id==id) return &points[i];
        if (count==256) return nullptr;
        points[count].id=id;
        return &points[count++];
    }
};

// The input driver supplies a batch without sample timestamps. Deliver it once
// at offset zero, even when a large audio callback spans multiple process calls.
struct MidiInput final : IEventList {
    JT_HOST_INTERFACE(IEventList)
    enum { capacity=4096 };
    Event events[capacity];
    int32 count=0;
    std::atomic<ParamID> mappings[16][kCountCtrlNumber];
    std::bitset<128> held[16];
    std::atomic<bool> reset{false};

    int32 PLUGIN_API getEventCount() override { return count; }
    tresult PLUGIN_API getEvent(int32 index, Event& event) override {
        if (index<0 || index>=count) return kInvalidArgument;
        event=events[index];
        return kResultOk;
    }
    tresult PLUGIN_API addEvent(Event& event) override {
        if (count==capacity) return kResultFalse;
        events[count++]=event;
        return kResultOk;
    }

    // Query the controller outside the audio callback.
    void mapControls(IEditController* controller) {
        auto mapping=query<IMidiMapping>(controller,INLINE_UID_OF(IMidiMapping));
        for (int16 ch=0; ch<16; ++ch) {
            for (int cc=0; cc<kCountCtrlNumber; ++cc) {
                ParamID id=kNoParamId;
                if (mapping && mapping->getMidiControllerAssignment(0,ch,cc,id)!=kResultOk)
                    id=kNoParamId;
                mappings[ch][cc].store(id,std::memory_order_relaxed);
            }
        }
    }
    void control(Changes& changes,int ch,int cc,double value) {
        const auto id=mappings[ch][cc].load(std::memory_order_relaxed);
        if (id==kNoParamId) return;
        int32 index=0;
        if (auto* queue=changes.addParameterData(id,index))
            queue->addPoint(0,value,index);
    }
    void note(int ch,int pitch,float velocity,bool on) {
        Event event{};
        event.flags=Event::kIsLive;
        if (on) {
            event.type=Event::kNoteOnEvent;
            event.noteOn.channel=ch;
            event.noteOn.pitch=pitch;
            event.noteOn.velocity=velocity;
            event.noteOn.noteId=-1;
        } else {
            event.type=Event::kNoteOffEvent;
            event.noteOff.channel=ch;
            event.noteOff.pitch=pitch;
            event.noteOff.velocity=velocity;
            event.noteOff.noteId=-1;
        }
        if (addEvent(event)==kResultOk) held[ch].set(pitch,on);
        else reset=true;
    }
    void releaseNotes(Changes& changes,int ch) {
        control(changes,ch,64,0);
        for (int pitch=0; pitch<128; ++pitch)
            if (held[ch].test(pitch)) note(ch,pitch,0,false);
    }
    void read(const std::vector<midi::MidiMessage>& messages,Changes& changes) {
        if (reset.exchange(false))
            for (int ch=0;ch<16;++ch) releaseNotes(changes,ch);
        for (const auto& msg:messages) {
            const int ch=msg.getChannel(), a=msg.getData1(), b=msg.getData2();
            if (a>127 || b>127) continue;
            switch (msg.getStatus() & 0xf0) {
            case 0x80: case 0x90:
                note(ch,a,b/127.f,msg.isNoteOn() && b!=0);
                break;
            case 0xa0: {
                Event event{};
                event.flags=Event::kIsLive;
                event.type=Event::kPolyPressureEvent;
                event.polyPressure.channel=ch;
                event.polyPressure.pitch=a;
                event.polyPressure.pressure=b/127.f;
                event.polyPressure.noteId=-1;
                addEvent(event);
                break;
            }
            case 0xb0:
                if (a==120 || a==123) releaseNotes(changes,ch);
                control(changes,ch,a,b/127.);
                break;
            case 0xd0: control(changes,ch,kAfterTouch,a/127.); break;
            case 0xe0: control(changes,ch,kPitchBend,(a+(b<<7))/16383.); break;
            }
        }
    }
};

struct Handler : IComponentHandler {
    JT_HOST_INTERFACE(IComponentHandler)
    struct Edit { ParamID id; ParamValue value; };
    Edit edits[1024];
    std::atomic<unsigned> head{0},tail{0};
    std::atomic<int32> restart{0};
    tresult PLUGIN_API beginEdit(ParamID) override { return kResultOk; }
    tresult PLUGIN_API endEdit(ParamID) override { return kResultOk; }
    tresult PLUGIN_API performEdit(ParamID id,ParamValue value) override {
        const unsigned i=head.load(std::memory_order_relaxed);
        if (i-tail.load(std::memory_order_acquire)>=1024) return kResultFalse;
        edits[i%1024]={id,value};
        head.store(i+1,std::memory_order_release);
        return kResultOk;
    }
    tresult PLUGIN_API restartComponent(int32 flags) override {
        restart.fetch_or(flags);
        return kResultOk;
    }
    void drain(Changes& changes) {
        changes.count=0;
        unsigned i=tail.load(std::memory_order_relaxed);
        const auto end=head.load(std::memory_order_acquire);
        while (i!=end && changes.count<256) {
            const auto edit=edits[i++%1024];
            int32 idx=0;
            auto* queue=changes.addParameterData(edit.id,idx);
            queue->addPoint(0,edit.value,idx);
        }
        tail.store(i,std::memory_order_release);
    }
};
}
