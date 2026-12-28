#pragma once
#include "audio/core/Plugins.h"
#include <memory>

namespace vst3 {
class Plugin final : public audio::Plugin {
public:
    static Plugin* create(const audio::PluginDescriptor&, int rate, const QByteArray& state);
    ~Plugin() override;
    bool isVirtualInstrument() const override;
    void setBypass(bool state) override;
    void start() override;
    void suspend() override;
    void resume() override;
    void setSampleRate(int rate) override;
    void process(const audio::SamplesBuffer&, audio::SamplesBuffer&, std::vector<midi::MidiMessage>&) override;
    void openEditor(const QPoint&) override;
    void closeEditor() override;
    void updateGui() override;
    QString getPath() const override { return descriptor.getPath(); }
    QByteArray getSerializedData() const override;
    void restoreFromSerializedData(const QByteArray&) override;
private:
    explicit Plugin(const audio::PluginDescriptor&);
    struct Engine;
    std::unique_ptr<Engine> engine;
};
}
