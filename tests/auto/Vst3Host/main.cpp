#include "vst/Vst3Plugin.h"
#include "vst/Vst3Host.h"
#include "vst/Vst3Catalog.h"
#include "audio/core/SamplesBuffer.h"
#include <QFile>
#include <QTimer>
#define CHECK(x) do { if (!(x)) qFatal("Failed: %s",#x); } while(0)
int main(int argc,char** argv)
{
    QApplication app(argc,argv);
    CHECK(argc==2);
    QFile results(argv[1]);
    CHECK(results.open(QIODevice::ReadOnly));
    auto records=results.readAll();
    auto entries=vst3::catalog(records,{});
    CHECK(entries.size()==2);
    auto d=audio::PluginDescriptor::fromString(entries.first().toString());
    CHECK(d.getName()=="Gain; test" && d.getPath()==entries.first().getPath());
    CHECK(vst3::catalog(records,{d.getPath().mid(33)}).isEmpty());
    using Instance=std::unique_ptr<vst3::Plugin>;
    Instance original(vst3::Plugin::create(d,48000,{}));
    CHECK(original && !original->isVirtualInstrument());
    Instance keys(vst3::Plugin::create(entries.last(),48000,{}));
    CHECK(keys && keys->isVirtualInstrument());
    auto play=[&](std::vector<midi::MidiMessage> messages,float velocity,float starts) {
        audio::SamplesBuffer in(2,4123),out(2,4123);
        in.zero();out.zero();
        keys->process(in,out,messages);
        for (int i=0;i<4123;++i) {
            CHECK(out.get(0,i)==velocity);
            CHECK(out.get(1,i)==starts);
        }
    };
    const midi::MidiMessage on(0x7f3c92,0);
    play({on},1,.125f);
    play({},1,.125f);
    play({midi::MidiMessage(0x4007b2,0)},64.f/127.f,.125f);
    play({midi::MidiMessage(0x003c92,0)},0,.125f);
    play({on},64.f/127.f,.25f);
    play({midi::MidiMessage(0x403c82,0)},0,.25f);
    play({on},64.f/127.f,.375f);
    keys->setBypass(true);keys->setBypass(false);
    play({},0,.375f);
    keys->setSampleRate(44100);
    play({on},64.f/127.f,.5f);
    play({midi::MidiMessage(0x007bb2,0)},0,.5f);
    keys.reset();
    auto state=original->getSerializedData();
    CHECK(state.size()>=12);
    float gain=0.25f;
    std::memcpy(state.data()+8,&gain,4);
    Instance restored(vst3::Plugin::create(d,44100,state));
    CHECK(restored && restored->getSerializedData()==state);
    CHECK(!Instance(vst3::Plugin::create(d,48000,state.left(10))));
    original.reset();
    std::vector<midi::MidiMessage> midi;
    restored->suspend(); restored->resume(); restored->setSampleRate(96000);
    for (int n:{1,64,511,4096,4123}) {
        audio::SamplesBuffer in(2,n),out(2,n);
        for (int c=0;c<2;++c) std::fill_n(in.getSamplesArray(c),n,c?-.5f:1.f);
        restored->process(in,out,midi);
        for (int i=0;i<n;++i) {
            CHECK(out.getSamplesArray(0)[i]==.25f);
            CHECK(out.getSamplesArray(1)[i]==-.125f);
        }
    }
    for (int i=0;i<2;++i) {
        restored->openEditor(QPoint(400,300));
        QWidget* dialog=nullptr;
        for (auto* w:app.topLevelWidgets()) if (w->isVisible()) dialog=w;
        CHECK(dialog && dialog->size()==QSize(360,180));
#ifdef Q_OS_LINUX
        QEventLoop wait;
        QTimer::singleShot(30,&wait,&QEventLoop::quit);
        wait.exec();
#endif
        audio::SamplesBuffer in(2,64),out(2,64);
        in.set(0,0,1.f);
        restored->process(in,out,midi);
        CHECK(out.get(0,0)==.75f);
        dialog->close();
        app.processEvents();
    }
    vst3::Handler handler;
    vst3::Changes changes;
    handler.performEdit(7,.1);handler.performEdit(7,.9);handler.performEdit(8,.2);
    handler.drain(changes);
    CHECK(changes.count==2 && changes.points[0].value==.9);
    handler.drain(changes);
    CHECK(!changes.count);
    qInfo()<<"Host tests passed";
}
