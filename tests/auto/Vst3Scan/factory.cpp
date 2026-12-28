#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include <cstring>
#include <cstdlib>

using namespace Steinberg;
class Factory final : public IPluginFactory2 {
public:
    uint32 PLUGIN_API addRef() override { return ++refs; }
    uint32 PLUGIN_API release() override { return --refs; }
    tresult PLUGIN_API queryInterface(const TUID id,void** ptr) override {
        if (std::memcmp(id,INLINE_UID_OF(IPluginFactory2),16)) return kNoInterface;
        *ptr=static_cast<IPluginFactory2*>(this);
        addRef();
        return kResultOk;
    }
    tresult PLUGIN_API getFactoryInfo(PFactoryInfo* info) override {
        std::strcpy(info->vendor,"Test Vendor");
        return kResultOk;
    }
    int32 PLUGIN_API countClasses() override { return 6; }
    tresult PLUGIN_API getClassInfo(int32,PClassInfo*) override { return kNotImplemented; }
    tresult PLUGIN_API createInstance(FIDString,FIDString,void**) override { std::abort(); }
    tresult PLUGIN_API getClassInfo2(int32 i,PClassInfo2* info) override {
        std::memset(info->cid,i==5?1:i+1,16);
        std::strcpy(info->category,i==4?"Component Controller Class":kVstAudioEffectClass);
        std::strcpy(info->subCategories,i==2?"Instrument|Synth":i==3?"Fx|Generator":"Fx|Delay");
        std::strcpy(info->name,i==0?"Echo":i==2?"Keys":"Delay");
        return kResultOk;
    }
    uint32 refs=1;
};
#ifdef _WIN32
#define EXPORT __declspec(dllexport)
#else
#define EXPORT
#endif
extern "C" EXPORT IPluginFactory* PLUGIN_API GetPluginFactory() {
#ifdef TEST_FAILURE
    std::abort();
#endif
    static Factory factory;
    return &factory;
}
