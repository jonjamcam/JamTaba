// Minimal non-Qt host. Exercise the exported factory and an actual X11 parent.
#include "pluginterfaces/base/funknownimpl.h"
#include "pluginterfaces/base/ipluginbase.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include <X11/Xlib.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <unistd.h>

using namespace Steinberg;
using namespace Steinberg::Vst;
#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "failed at %d: %s\n", __LINE__, #expr); std::abort(); } } while (0)

struct Frame final : U::Implements<U::Directly<IPlugFrame, Linux::IRunLoop>> {
    IPtr<Linux::ITimerHandler> timer;
    tresult resizeView(IPlugView* v, ViewRect* size) override { return v->onSize(size); }
    tresult registerEventHandler(Linux::IEventHandler*, Linux::FileDescriptor) override { return kNotImplemented; }
    tresult unregisterEventHandler(Linux::IEventHandler*) override { return kNotImplemented; }
    tresult registerTimer(Linux::ITimerHandler* h, Linux::TimerInterval ms) override {
        CHECK(!timer && h && ms);
        timer = h;
        return kResultOk;
    }
    tresult unregisterTimer(Linux::ITimerHandler* h) override {
        CHECK(timer.get() == h);
        timer = nullptr;
        return kResultOk;
    }
};

static bool embedded(Display* display, Window parent) {
    Window root, ancestor, *children = nullptr;
    unsigned count = 0;
    CHECK(XQueryTree(display, parent, &root, &ancestor, &children, &count));
    bool visible = false;
    for (unsigned i = 0; i < count; ++i) {
        XWindowAttributes a{};
        CHECK(XGetWindowAttributes(display, children[i], &a));
        visible |= a.map_state == IsViewable && a.width >= 900 && a.height >= 500;
    }
    XFree(children);
    return visible;
}

static void exercise(IPluginFactory* factory) {
    PClassInfo info{};
    for (int i = 0; i < factory->countClasses(); ++i) {
        CHECK(factory->getClassInfo(i, &info) == kResultOk);
        if (!std::strcmp(info.category, kVstAudioEffectClass)) break;
    }
    IComponent* component = nullptr;
    CHECK(factory->createInstance(info.cid, IComponent::iid, (void**)&component) == kResultOk);
    CHECK(component->initialize(nullptr) == kResultOk);
    TUID cid{};
    CHECK(component->getControllerClassId(cid) == kResultOk);
    IEditController* controller = nullptr;
    CHECK(factory->createInstance(cid, IEditController::iid, (void**)&controller) == kResultOk);
    CHECK(controller->initialize(nullptr) == kResultOk);
    FUnknownPtr<IAudioProcessor> audio(component);
    ProcessSetup setup{kRealtime, kSample32, 256, 48000};
    CHECK(audio && audio->setupProcessing(setup) == kResultOk);
    CHECK(component->setActive(true) == kResultOk);
    CHECK(audio->setProcessing(true) == kResultOk);
    ProcessData block{};
    AudioBusBuffers buses[8]{};
    float data[8][2][256]{};
    float* channels[8][2]{};
    for (int i=0; i<8; ++i) {
        buses[i].numChannels = 2;
        buses[i].channelBuffers32 = channels[i];
        for (int c=0; c<2; ++c) channels[i][c] = data[i][c];
    }
    block.numSamples = 256;
    block.numInputs = block.numOutputs = 4;
    block.inputs = buses;
    block.outputs = buses + 4;
    bool signal = false;
    for (int n=0; n<64; ++n) {
        for (int i=0; i<256; ++i)
            data[0][0][i] = data[0][1][i] = .2f * std::sin(i * .1f);
        CHECK(audio->process(block) == kResultOk);
        for (float sample : data[4][0]) {
            CHECK(std::isfinite(sample));
            signal |= std::abs(sample) > 0.0001;
        }
    }
    CHECK(signal);
    std::puts("Stereo processing passed at 48 kHz");
    auto display = XOpenDisplay(nullptr);
    CHECK(display);
    auto frame = owned(new Frame);
    auto view = owned(controller->createView(ViewType::kEditor));
    CHECK(view && view->setFrame(frame) == kResultOk);
    for (int pass=0; pass<2; ++pass) {
        Window parent = XCreateSimpleWindow(display, DefaultRootWindow(display), 0,0,1100,700,0,0,0);
        XMapWindow(display, parent);
        XSync(display, False);
        CHECK(view->attached(reinterpret_cast<void*>(parent), kPlatformTypeX11EmbedWindowID) == kResultOk);
        ViewRect size(0,0,1100,700);
        CHECK(view->onSize(&size) == kResultOk);
        for (int i=0; i<30; ++i) {
            CHECK(frame->timer);
            frame->timer->onTimer();
            usleep(16000);
        }
        CHECK(embedded(display, parent));
        CHECK(view->removed() == kResultOk);
        CHECK(!frame->timer);
        CHECK(!embedded(display, parent));
        XDestroyWindow(display, parent);
        XSync(display, False);
    }
    view->setFrame(nullptr);
    view = nullptr;
    XCloseDisplay(display);
    std::puts("X11 attach, resize, detach and reopen passed");
    CHECK(audio->setProcessing(false) == kResultOk);
    CHECK(component->setActive(false) == kResultOk);
    controller->terminate();
    controller->release();
    component->terminate();
    component->release();
}

int main(int argc, char** argv) {
    CHECK(argc == 2);
    void* module = dlopen(argv[1], RTLD_NOW | RTLD_LOCAL);
    if (!module) { std::fprintf(stderr, "%s\n", dlerror()); return 1; }
    auto enter = reinterpret_cast<bool(*)(void*)>(dlsym(module, "ModuleEntry"));
    auto leave = reinterpret_cast<bool(*)()>(dlsym(module, "ModuleExit"));
    auto get = reinterpret_cast<IPluginFactory*(*)()>(dlsym(module, "GetPluginFactory"));
    CHECK(enter && leave && get && enter(module));
    auto factory = get();
    CHECK(factory);
    exercise(factory);
    factory->release();
    CHECK(leave());
    CHECK(dlclose(module) == 0);
}
