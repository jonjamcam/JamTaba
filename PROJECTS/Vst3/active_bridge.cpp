#include <QFrame>
#include "gui/OutputSelector.h"
#include "gui/ListenColors.h"
#include "gui/ListenUrlCheck.h"
#include "gui/Vst3Receive.h"
#include "gui/LooperWindow.h"
#include <QFileDialog>
#include <QMessageBox>
#include <QSpinBox>
#include <QPointer>
#include <QDir>
#include <algorithm>
#include <QFileInfo>
#include <QLockFile>
#include <QComboBox>
#include <QUrl>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QHBoxLayout>
#include <QSignalBlocker>
#include "audio/vorbis/Vorbis.h"
#include <QFormLayout>
#include <QCheckBox>
#include <QLabel>
#include <QPointer>
#include "gui/widgets/BoostSpinBox.h"
#include "gui/widgets/InstrumentsMenu.h"
#include <QPushButton>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QFile>
#include <QSaveFile>
#include <QSignalBlocker>
#include <atomic>
#include <cmath>
#include <climits>
#include "audio/core/SamplesBuffer.h"
#include "gui/widgets/Slider.h"
#include "JamTabaPlugin.h"
#include "MainControllerPlugin.h"
#include "Configurator.h"
#include <QApplication>
#include <QLabel>
#include <QKeyEvent>
#include <QLineEdit>
#include <QSettings>
#include <QMenuBar>
#include <QActionGroup>
#include <QHash>
#include "gui/ThemeLoader.h"
#include "gui/widgets/MapWidget.h"
#include <QMenu>
#include <QDialog>
#include <QGroupBox>
#include <QButtonGroup>
#include <QRadioButton>
#include <QVBoxLayout>
#include "ui_PreferencesDialog.h"
#include <QRegularExpression>
#include "MainWindowPlugin.h"
#include "loginserver/LoginService.h"
#include <QThread>
#include <QStandardPaths>
#include <memory>
#include <mutex>
#include "audio/core/LocalInputNode.h"
#include "host_view.h"
#ifdef _WIN32
#include <mmsystem.h>
#elif defined(__linux__)
#include <QWindow>
#include <QScreen>
#else
#include <QMacNativeWidget>
#include <QScreen>
#include <pthread.h>
#include "../mac/qt_host.h"
QMacNativeWidget* createMacView();
void attachMacView(QMacNativeWidget*, void*, int, int);
void detachMacView(QMacNativeWidget*);
#endif
#include <QEvent>
#include <QTimer>
#include <QTabWidget>
#include <QGridLayout>
#include <QScrollArea>
#include <cstdio>

namespace {
// One complete line per write so the last checkpoint survives a host crash.
// Never called by processDiagnosticAudio.
void trace32(const char* stage, int detail = 0) {
#ifdef _WIN32
    const DWORD saved = GetLastError();
    wchar_t path[MAX_PATH] = {};
    DWORD n = GetTempPathW(MAX_PATH, path);
    if (n && n < MAX_PATH && wcscat_s(path, MAX_PATH, L"JamTaba-32.log") == 0) {
        HANDLE h = CreateFileW(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (h != INVALID_HANDLE_VALUE) {
            char line[256];
            int size = std::snprintf(line, sizeof(line), "%llu ms pid=%lu tid=%lu %s %d\r\n",
                GetTickCount64(), GetCurrentProcessId(), GetCurrentThreadId(), stage, detail);
            DWORD written = 0;
            if (size > 0 && size < int(sizeof(line))) WriteFile(h, line, size, &written, nullptr);
            CloseHandle(h);
        }
    }
    SetLastError(saved);
#else
    Q_UNUSED(stage); Q_UNUSED(detail);
#ifdef __linux__
    if (qEnvironmentVariableIsSet("JT_VST3_TRACE"))
        std::fprintf(stderr, "Jamtaba VST3: %s %d\n", stage, detail);
#endif
#endif
}

// Sample settled tab geometry, including changes caused by hiding the sidebar.
class RoomLayoutTrace final : public QObject {
    QTimer settled;
public:
    explicit RoomLayoutTrace(QTabWidget* tabs) : QObject(tabs) {
        settled.setSingleShot(true);
        settled.setInterval(150);
        connect(&settled, &QTimer::timeout, this, [tabs] {
            const int width = tabs->width();
            trace32("editor width", tabs->window()->width());
            trace32("room tab width", width);
            trace32("room columns by width", width >= 860 ? 2 : 1);
            auto scroll = tabs->findChild<QScrollArea*>("allRoomsScroll");
            if (!scroll || !scroll->widget()) return;
            trace32("room viewport width", scroll->viewport()->width());
            auto grid = qobject_cast<QGridLayout*>(scroll->widget()->layout());
            if (grid) {
                trace32("room grid items", grid->count());
                trace32("room columns occupied", grid->itemAtPosition(0, 1) ? 2 :
                         (grid->itemAtPosition(0, 0) ? 1 : 0));
            }
        });
        tabs->installEventFilter(this);
    }
    bool eventFilter(QObject*, QEvent* event) override {
        if (event->type() == QEvent::Resize || event->type() == QEvent::Show)
            settled.start();
        return false;
    }
};

class PreviewTrace final : public QObject {
    int remaining = 250;
public:
    explicit PreviewTrace(QWidget* window) : QObject(window) {
        window->installEventFilter(this);
        for (int delay : {250, 500, 1000, 1500, 2000, 3000, 5000})
            QTimer::singleShot(delay, this, [delay] { trace32("GUI heartbeat", delay); });
    }
    bool eventFilter(QObject*, QEvent* event) override {
        if (remaining <= 0) return false;
        switch (event->type()) {
        case QEvent::Show: case QEvent::Hide: case QEvent::Resize:
        case QEvent::DeferredDelete:
            --remaining;
            trace32("preview Qt event", int(event->type()));
            break;
        default: break;
        }
        return false;
    }
};
}

class BridgeController final : public MainControllerPlugin {
public:
    BridgeController(const Settings& s, JamTabaPlugin* p) : MainControllerPlugin(s,p) {}
    QString getJamtabaFlavor() const override { return "Vst Plugin"; }
    void resizePluginEditor(int,int) override {}
};
// The host view can outlive several processor activations. Only the VST3
// view owns the attachment. Removing it cancels any queued reattachment.
struct EditorAttachment {
    HostView parent;
    int width, height;
    EditorAttachment(HostView window, int w, int h) : parent(window), width(w), height(h) {}
};
using EditorHandle = std::shared_ptr<EditorAttachment>;
// Single GUI/state target. Only the audio thread owns the ramp.
struct LocalFader {
    std::atomic<int> boostDb{0};
    int previousBoost = 0, boostFrames = 0;
    float trim = 1, trimTarget = 1, trimStep = 0;
    std::atomic<bool> swapped{false};
    float swapMix = 0, swapStep = 0;
    int swapTarget = -1, swapFrames = 0;
    std::atomic<int> position{100}, pan{0}, panMode{2};
    // AudioNode::updateGains for PanSlider's nine positions.
    // Right gain is sin((pan + 4) * pi/16), left is its mirror.
    int previousPan = -5, previousMode = -1, panFrames = 0;
    float l = 1, r = 1, dl = 0, dr = 0, endL = 1, endR = 1;
    std::atomic<bool> muted{false}, soloed{false};
    static_assert(ATOMIC_INT_LOCK_FREE == 2, "Fader needs lock-free integers");
    int previous = -1, remaining = 0;
    float gain = 1, target = 1, step = 0;

    void applyBoost(audio::SamplesBuffer& buffer, int rate) {
        const int boost = boostDb.load(std::memory_order_relaxed);
        if (boost != previousBoost) {
            previousBoost = boost;
            trimTarget = std::pow(10.f, boost / 20.f);
            if (previous < 0) trim = trimTarget;
            boostFrames = trim == trimTarget ? 0 : qMax(1, rate / 200);
            trimStep = boostFrames ? (trimTarget - trim) / boostFrames : 0;
        }
        if (!boostFrames && trim == 1.f) return;
        auto *left = buffer.getSamplesArray(0);
        auto *right = buffer.getSamplesArray(1);
        for (unsigned i = 0; i < buffer.getFrameLenght(); ++i) {
            if (boostFrames) {
                trim += trimStep;
                if (--boostFrames == 0) trim = trimTarget;
            }
            left[i] *= trim;
            right[i] *= trim;
        }
    }

    void apply(audio::SamplesBuffer& buffer, int rate) {
        applyBoost(buffer, rate);
        applyFader(buffer, rate, muted.load(std::memory_order_relaxed));
    }

    void applyFader(audio::SamplesBuffer& buffer, int rate, bool silent = false) {
        const int value = silent ? 0 : position.load(std::memory_order_relaxed);
        if (value != previous) {
            const float x = value / 100.0f;
            target = x * x * x; // AudioSlider's original cubic law
            if (previous < 0) gain = target; // restored before first audio
            remaining = gain == target ? 0 : qMax(1, rate / 200);
            step = remaining ? (target - gain) / remaining : 0;
            previous = value;
        }
        const int p = pan.load(std::memory_order_relaxed);
        const int mode = panMode.load(std::memory_order_relaxed);
        if (p != previousPan || mode != previousMode) {
            previousMode = mode;
            const auto gains = audio::panGains(p * .25f, mode);
            endL = gains.left;
            endR = gains.right;
            if (previousPan == -5) {
                l = endL;
                r = endR;
            } else {
                panFrames = qMax(1, rate / 200);
                dl = (endL - l) / panFrames;
                dr = (endR - r) / panFrames;
            }
            previousPan = p;
        }
        const int targetSwap = swapped.load(std::memory_order_relaxed) ? 1 : 0;
        if (targetSwap != swapTarget) {
            if (swapTarget < 0) swapMix = float(targetSwap);
            swapTarget = targetSwap;
            swapFrames = swapMix == swapTarget ? 0 : qMax(1, rate / 200);
            swapStep = swapFrames ? (swapTarget - swapMix) / swapFrames : 0;
        }
        float* left = buffer.getSamplesArray(0);
        float* right = buffer.getSamplesArray(1);
        for (unsigned i = 0; i < buffer.getFrameLenght(); ++i) {
            if (remaining) {
                gain += step;
                if (--remaining == 0) gain = target;
            }
            if (panFrames) {
                l += dl;
                r += dr;
                if (--panFrames == 0) { l = endL; r = endR; }
            }
            if (swapFrames) {
                swapMix += swapStep;
                if (--swapFrames == 0) swapMix = float(swapTarget);
            }
            if (swapMix > 0) {
                const float a = left[i], b = right[i];
                left[i] = swapMix == 1 ? b : a * (1 - swapMix) + b * swapMix;
                right[i] = swapMix == 1 ? a : b * (1 - swapMix) + a * swapMix;
            }
            left[i] *= gain * l;
            right[i] *= gain * r;
        }
    }
};

// Only the audio thread touches the ramp. The editor publishes a linear position.
struct MasterFader {
    std::atomic<int> position{100};
    int previous = -1, remaining = 0;
    float gain = 1, target = 1, step = 0;

    void apply(audio::SamplesBuffer& out, int rate) {
        const int p = position.load(std::memory_order_relaxed);
        if (p != previous) {
            const float linear = p * 0.01f;
            target = linear * linear * linear;
            if (previous < 0) gain = target;
            previous = p;
            remaining = gain == target ? 0 : qMax(1, rate / 200);
            step = remaining ? (target - gain) / remaining : 0;
        }
        if (!remaining && gain == 1) return;
        float* left = out.getSamplesArray(0);
        float* right = out.getSamplesArray(1);
        const int frames = out.getFrameLenght();
        for (int i = 0; i < frames; ++i) {
            if (remaining) gain = --remaining ? gain + step : target;
            left[i] *= gain;
            right[i] *= gain;
        }
    }
};

struct EditorState {
    MasterFader master;
    LocalFader fader;
    std::atomic<bool> sharedLevel{false};
    std::weak_ptr<EditorAttachment> attached;
    QString username;
    bool hasUsername = false;
    QList<login::RoomInfo> rooms;
};

class BridgePlugin final : public JamTabaPlugin {
public:
    EditorState editor;
    int rate = 44100;
    BridgePlugin() : JamTabaPlugin(2,2) {}
    void initialize() override {
        if (!qApp || controller || instanceIsInitialized || QThread::currentThread() != qApp->thread()) return;
        Settings settings;
        settings.load();
        controller.reset(createPluginMainController(settings, this));
        controller->setProperty("vst3ExternalMaster", true);
        controller->setSampleRate(getSampleRate());
        trace32("controller start");
        controller->start();
        running = true;
        instanceIsInitialized = true;
    }
    void shutdown() {
        if (controller) { controller->stop(); close(); controller.reset(); }
    }
    QString getHostName() override { return "VST3"; }
    float getSampleRate() const override { return rate; }
    std::atomic<int> hostTempo{0},hostPosition{0};
    std::atomic<bool> playing{false};
    int getHostBpm() const override { return hostTempo.load(); }
protected:
    bool hostIsPlaying() const override { return playing.load(); }
    qint32 getStartPositionForHostSync() const override { return hostPosition.load(); }
    MainControllerPlugin* createPluginMainController(const Settings& s, JamTabaPlugin* p) const override {
        return new BridgeController(s,p);
    }
};
extern "C" void applyFallbackMaster(void* p, audio::SamplesBuffer* buffer, int rate) {
    static_cast<BridgePlugin*>(p)->editor.master.apply(*buffer, rate);
}

extern "C" void applyLocalFader(void* p, audio::SamplesBuffer* buffer, int rate) {
    static_cast<BridgePlugin*>(p)->editor.fader.apply(*buffer, rate);
}
extern "C" void restoreLocalFader(void* p, int value) {
    auto& editor = static_cast<BridgePlugin*>(p)->editor;
    if (!editor.sharedLevel.load()) editor.fader.position.store(value);
}
extern "C" void* createInactiveJamTabaBridge() { return new BridgePlugin; }
extern "C" void destroyInactiveJamTabaBridge(void* p) { delete static_cast<BridgePlugin*>(p); }

namespace {
// One audio producer, one Qt consumer. A stalled editor may drop meter
// readings, but never makes audio wait. Each slot describes one stereo block.
struct StereoMeter {
    struct Block {
        float peak[2] = {};
        double energy[2] = {};
        unsigned frames = 0;
    };
    static constexpr unsigned count = 256;
    Block blocks[count];
    std::atomic<unsigned> written{0}, read{0};
    std::atomic<unsigned> visible{0};
    static_assert(ATOMIC_INT_LOCK_FREE == 2, "Meter needs lock-free indices");

    void capture(const audio::SamplesBuffer& input) {
        if (!visible.load(std::memory_order_relaxed)) return;
        const unsigned w = written.load(std::memory_order_relaxed);
        const unsigned next = (w + 1) % count;
        if (next == read.load(std::memory_order_acquire)) return;
        Block b;
        b.frames = input.getFrameLenght();
        for (unsigned c = 0; c < 2; ++c) {
            const float* samples = input.getSamplesArray(c);
            for (unsigned i = 0; i < b.frames; ++i) {
                const float a = std::fabs(samples[i]);
                if (a > b.peak[c]) b.peak[c] = a;
                b.energy[c] += double(a) * a;
            }
        }
        blocks[w] = b;
        written.store(next, std::memory_order_release);
    }

    void refresh(AudioSlider* slider) {
        const bool shown = slider->isVisible();
        visible.store(shown, std::memory_order_relaxed);
        const unsigned end = written.load(std::memory_order_acquire);
        unsigned r = read.load(std::memory_order_relaxed);
        Block sum;
        while (r != end) {
            const Block& b = blocks[r];
            sum.frames += b.frames;
            for (unsigned c = 0; c < 2; ++c) {
                if (b.peak[c] > sum.peak[c]) sum.peak[c] = b.peak[c];
                sum.energy[c] += b.energy[c];
            }
            r = (r + 1) % count;
        }
        read.store(end, std::memory_order_release);
        if (!shown) return;
        const double frames = sum.frames ? sum.frames : 1;
        slider->setPeak(sum.peak[0], sum.peak[1],
                        float(std::sqrt(sum.energy[0] / frames)),
                        float(std::sqrt(sum.energy[1] / frames)));
    }
};

// Use the original inputs schema in Revival's separate Vst3Plugin folder.
// Merge only the first local gain. Never replace a malformed file.
namespace Vst3Profile {
static QString iniPath() {
    return QSettings(QSettings::IniFormat, QSettings::UserScope, "Jamtaba Classic", "VST3").fileName();
}
static QString profilePath(const QString& ini) {
    return QFileInfo(ini).absoluteDir().absoluteFilePath("Vst3Plugin/Jamtaba64.json");
}
static bool read(const QString& path, QJsonObject& root) {
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return false;
    const auto doc = QJsonDocument::fromJson(file.readAll());
    if (file.error() != QFileDevice::NoError || !doc.isObject()) return false;
    root = doc.object();
    return true;
}
static bool write(const QString& path, const QJsonObject& root) {
    QSaveFile file(path);
    const auto data = QJsonDocument(root).toJson();
    return file.open(QIODevice::WriteOnly) && file.write(data) == data.size() && file.commit();
}
static QString marker(const QString& path) { return path + ".migrated"; }
static bool layoutMigrated(const QString& path) {
    QFile flag(marker(path));
    return flag.open(QIODevice::ReadOnly) && flag.readLine() == "layout-v1";
}
static bool migrate(const QString& ini, const QString& legacy) {
    const QString path = profilePath(ini);
    if (layoutMigrated(path)) return true;
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return false;
    QLockFile lock(path + ".migration.lock");
    if (!lock.tryLock(1000)) return false;
    if (layoutMigrated(path)) return true;
    const bool firstImport = !QFile::exists(marker(path)) && !QFile::exists(path);
    QJsonObject root;
    if (QFile::exists(path) && !read(path, root)) return false;
    const auto before = root;
    if (firstImport) {
        if (QFile::exists(legacy) && !read(legacy, root)) qWarning("Unreadable legacy VST3 settings retained");
        if (QFile::exists(ini)) {
            QSettings old(ini, QSettings::IniFormat);
            if (old.contains("username")) root["userName"] = old.value("username").toString();
            const QSize size = old.value("browser/editorSize").toSize();
            if (!size.isEmpty()) root["vst3EditorSize"] = QJsonArray{size.width(), size.height()};
            if (old.status() != QSettings::NoError) return false;
        }
    }
    // Build 30A already migrated the other fields. Never restore them after a reset.
    if (QFile::exists(ini)) {
        QSettings old(ini, QSettings::IniFormat);
        if (!root.contains("vst3ChatCollapsed") && old.contains("browser/chatCollapsed"))
            root["vst3ChatCollapsed"] = old.value("browser/chatCollapsed").toBool();
        if (!root.contains("vst3ShowControls") && old.contains("browser/showControls"))
            root["vst3ShowControls"] = old.value("browser/showControls").toBool();
        if (old.status() != QSettings::NoError) return false;
    }
    if (root != before && !write(path, root)) return false;
    // Keep the marker when the user removes the JSON to restore defaults.
    QSaveFile done(marker(path));
    return done.open(QIODevice::WriteOnly) && done.write("layout-v1") == 9 && done.commit();
}
static QSize editorSize(const QString& ini) {
    const QString path = profilePath(ini);
    QJsonObject root;
    if (read(path, root)) {
        const auto size = root.value("vst3EditorSize").toArray();
        return QSize(size.at(0).toInt(), size.at(1).toInt());
    }
    if (!QFile::exists(path) && !QFile::exists(marker(path)))
        return QSettings(ini, QSettings::IniFormat).value("browser/editorSize").toSize();
    return {};
}
}
struct FaderSettings {
    QJsonObject pendingLayout;
    bool nameDirty = false;
    QString pendingName;
    QSize pendingSize;
    QString path;
    bool dirty = false;
    int pending = 100;
    bool muteDirty = false, pendingMute = false;
    bool panDirty = false;
    int pendingPan = 0, pendingMode = 0;
    bool modeDirty = false, swapDirty = false, pendingSwap = false;

    bool boostDirty = false;
    int pendingBoost = 0;
    bool meterDirty = false, pendingMax = true;
    int pendingMeter = 0;
    // The shared settings reader caps quality at High for legacy clients.
    // Restore the extended range only for the VST3 music encoder.
    float loadMusicQuality(float fallback) const {
        QJsonObject root;
        if (!readRoot(root)) return fallback;
        const float saved = float(root.value("audio").toObject().value("encodingQuality").toDouble(fallback));
        return saved >= vorbis::EncoderQualityLow && saved <= 0.9f ? saved : fallback;
    }
    bool qualityDirty = false;
    float pendingQuality = vorbis::EncoderQualityNormal;
    int pendingRate = 0;
    int loadRate() const {
        if (pendingRate) return pendingRate;
        QJsonObject root;
        if (!readRoot(root)) return 30;
        return qBound(10, root.value("Metering").toObject().value("refreshRate").toInt(30), 60);
    }
    QString pendingTheme;
    QString loadTheme() const {
        if (!pendingTheme.isEmpty()) return pendingTheme;
        QJsonObject root;
        return readRoot(root) ? root.value("theme").toString() : QString();
    }
    bool masterDirty = false;
    int pendingMaster = 100;

    int loadMaster() const {
        QJsonObject root;
        if (!readRoot(root)) return 100;
        const double v = root.value("masterGain").toDouble(1.0);
        return v >= 0 && v <= 1.48 ? qRound(v * 100) : 100;
    }

    int pendingInstrument = -1;

    int loadInstrument() const {
        if (pendingInstrument >= 0) return pendingInstrument;
        QJsonObject root;
        if (!readRoot(root)) return -1;
        return root.value("inputs").toObject().value("channels").toArray().at(0)
            .toObject().value("instrument").toInt(-1);
    }

    int loadBoost() const {
        QJsonObject root;
        if (!readRoot(root)) return 0;
        const int db = root.value("inputs").toObject().value("channels").toArray().at(0).toObject()
            .value("subchannels").toArray().at(0).toObject().value("boost").toInt();
        // Older default subchannels can contain 1 (unity).
        return BoostSpinBox::normalizedDb(db);
    }

    bool loadSwap() const {
        QJsonObject root;
        if (!readRoot(root)) return false;
        return root.value("inputs").toObject().value("channels").toArray().at(0).toObject()
            .value("subchannels").toArray().at(0).toObject().value("stereoInverted").toBool(false);
    }

    int loadMode() const {
        QJsonObject root;
        if (!readRoot(root)) return 2;
        const int mode = root.value("vst3LocalPanLaw").toInt(2);
        return mode >= 0 && mode <= 2 ? mode : 2;
    }

    bool readRoot(QJsonObject& root) const {
        QFile file(path);
        if (!file.exists()) return true;
        if (!file.open(QIODevice::ReadOnly)) return false;
        const auto doc = QJsonDocument::fromJson(file.readAll());
        if (!doc.isObject() || file.error() != QFileDevice::NoError) return false;
        root = doc.object();
        return true;
    }

    int load(bool& mute, int& pan) const {
        QJsonObject root;
        if (!readRoot(root)) return -1;
        const auto sub = root.value("inputs").toObject().value("channels").toArray()
            .at(0).toObject().value("subchannels").toArray().at(0).toObject();
        const double balance = sub.value("pan").toDouble(0);
        pan = balance >= -1 && balance <= 1 ? qRound(balance * 4) : 0;
        mute = sub.value("muted").toBool(false);
        const double gain = sub.value("gain").toDouble(-1);
        return gain >= 0 && gain <= 1.290001 ? qRound(gain * 100) : -1;
    }

    // Save browser preferences independently of the audio channel schema.
    bool flushLayout() {
        if (pendingLayout.isEmpty()) return true;
        QJsonObject root;
        if (!readRoot(root)) return false;
        for (auto it = pendingLayout.constBegin(); it != pendingLayout.constEnd(); ++it)
            root.insert(it.key(), it.value());
        if (!Vst3Profile::write(path, root)) return false;
        pendingLayout = QJsonObject();
        return true;
    }

    bool save() const {
        QJsonObject root;
        if (!readRoot(root)) return false;
        for (auto it = pendingLayout.constBegin(); it != pendingLayout.constEnd(); ++it)
            root.insert(it.key(), it.value());
        if (nameDirty) root["userName"] = pendingName;
        if (!pendingSize.isEmpty()) root["vst3EditorSize"] = QJsonArray{pendingSize.width(), pendingSize.height()};
        if (!pendingTheme.isEmpty()) root["theme"] = pendingTheme;
        if (qualityDirty) {
            const auto section = root.value("audio");
            if (!section.isUndefined() && !section.isObject()) return false;
            auto audio = section.toObject();
            audio["encodingQuality"] = pendingQuality;
            root["audio"] = audio;
        }
        if (meterDirty || pendingRate) {
            const auto existing = root.value("Metering");
            if (!existing.isUndefined() && !existing.isObject()) return false;
            auto meters = existing.toObject();
            if (meterDirty) {
                meters["meterOption"] = pendingMeter;
                meters["showMaxPeak"] = pendingMax;
            }
            if (pendingRate) meters["refreshRate"] = pendingRate;
            root["Metering"] = meters;
        }
        if (masterDirty) root["masterGain"] = pendingMaster / 100.0;
        if (modeDirty) root["vst3LocalPanLaw"] = pendingMode;
        const auto section = root.value("inputs");
        if (!section.isUndefined() && !section.isObject()) return false;
        auto inputs = section.toObject();
        auto first = [](const QJsonObject& obj, const QString& key, QJsonArray& list) {
            const auto val = obj.value(key);
            if (!val.isUndefined() && !val.isArray()) return false;
            list = val.toArray();
            return list.isEmpty() || list.at(0).isObject();
        };
        QJsonArray channels, subs;
        if (!first(inputs, "channels", channels)) return false;
        QJsonObject channel = channels.at(0).toObject();
        if (!first(channel, "subchannels", subs)) return false;
        if (subs.isEmpty()) {
            QJsonObject defaults;
            persistence::LocalInputTrackSettings(true).write(defaults);
            const auto standard = defaults.value("channels").toArray().at(0).toObject();
            if (channels.isEmpty()) channel = standard;
            subs = standard.value("subchannels").toArray();
            if (subs.isEmpty()) return false;
        }
        auto sub = subs.at(0).toObject();
        if (sub.contains("gain") && !sub.value("gain").isDouble()) return false;
        if (dirty) sub["gain"] = pending / 100.0;
        if (boostDirty) {
            if (sub.contains("boost") && !sub.value("boost").isDouble()) return false;
            sub["boost"] = pendingBoost;
        }
        if (swapDirty) {
            if (sub.contains("stereoInverted") && !sub.value("stereoInverted").isBool()) return false;
            sub["stereoInverted"] = pendingSwap;
        }
        if (panDirty) {
            if (sub.contains("pan") && !sub.value("pan").isDouble()) return false;
            sub["pan"] = pendingPan / 4.0;
        }
        if (muteDirty) {
            if (sub.contains("muted") && !sub.value("muted").isBool()) return false;
            sub["muted"] = pendingMute;
        }
        subs.replace(0, sub);
        if (pendingInstrument >= 0) channel["instrument"] = pendingInstrument;
        channel["subchannels"] = subs;
        if (channels.isEmpty()) channels.append(channel);
        else channels.replace(0, channel);
        inputs["channels"] = channels;
        root["inputs"] = inputs;
        const auto json = QJsonDocument(root).toJson();
        QSaveFile file(path);
        return file.open(QIODevice::WriteOnly) && file.write(json) == json.size() && file.commit();
    }

    void flush() {
        if (pendingLayout.isEmpty() && !nameDirty && pendingSize.isEmpty() && !dirty && !muteDirty && !panDirty && !modeDirty && !swapDirty && !boostDirty && !masterDirty && !meterDirty && !pendingRate && !qualityDirty && pendingInstrument < 0 && pendingTheme.isEmpty()) return;
        if (save()) {
            qualityDirty = false;
            pendingRate = 0;
            pendingInstrument = -1;
            dirty = muteDirty = panDirty = modeDirty = swapDirty = boostDirty = masterDirty = meterDirty = false;
            pendingLayout = QJsonObject();
            nameDirty = false;
            pendingSize = QSize();
            pendingTheme.clear();
        }
        else trace32("fader JSON save failed");
    }
};

// The original looper records the routed input pre-fader, then adds its
// own mix post-fader. A separate return keeps the main monitor single-pass.
struct RoomLoop {
    using Grid=vst3room::Receive::LoopGrid;
    std::mutex gate;
    // The editor and its layers live with the plug-in. Only the audio
    // connection belongs to a room. The GUI retains the stopped engine.
    QPointer<audio::Looper> retained;
    audio::Looper* engine=nullptr;
    QPointer<LooperWindow> window;
    QPointer<QWidget> room;
    int bpm=0,bpi=0;
    unsigned generation=0;
    qint64 edge=-1;
    audio::SamplesBuffer scratch{2,256};
    audio::SamplesBuffer monitor{2,65536};
    bool rendered=false, soloMonitor=false;
    // Per-cycle diagnostics before monitor routing. Publish only at the boundary.
    int renderedFrames=0, trailingZeros=0;
    std::atomic<int> lastSpan{0}, lastRendered{0}, lastZeros{0};
    std::atomic<int> loopPair{0};
    std::array<unsigned char,65536> replacesInput{};
    int source=0;

    void detach() {
        {
            std::lock_guard<std::mutex> lock(gate);
            engine=nullptr;
            edge=-1;
        }
        if(retained)retained->stop();
        if(window)window->hide();
        room=nullptr;
    }
    void render(vst3room::Receive& bus,audio::SamplesBuffer& raw,int frames,int panLaw,bool postPan,bool inputMuted) {
        rendered=soloMonitor=false;
        std::unique_lock<std::mutex> lock(gate,std::try_to_lock);
        if(!lock || !engine || frames<=0 || frames>65536)return;
        std::unique_lock<std::recursive_mutex> access(engine->hostMutex(),std::try_to_lock);
        if(!access)return;
        Grid g;
        if(!bus.loopGrid(g) || g.generation!=generation)return;
        monitor.setFrameLenght(frames);
        monitor.zero();
        std::fill_n(replacesInput.data(),frames,0);
        rendered=true;
        soloMonitor=engine->masterSoloed() && !engine->isStopped();
        for(int offset=0;offset<frames;){
            if(g.bpm!=bpm || g.bpi!=bpi || g.generation!=generation)break;
            if(edge!=g.first){
                if(edge>=0 && g.first>edge && g.first-edge<=INT_MAX){
                    lastRendered.store(renderedFrames);
                    lastZeros.store(trailingZeros);
                    lastSpan.store(int(g.first-edge));
                }
                renderedFrames=trailingZeros=0;
                edge=g.first;
                engine->startNewCycle(uint(g.last-g.first));
            }
            // Recover phase after a skipped callback without blocking the host.
            engine->setHostPosition(uint(g.now-g.first));
            const int count=qMin(qMin(256,frames-offset),int(g.last-g.now));
            scratch.setFrameLenght(count);
            for(int c=0;c<2;++c)
                std::copy_n(raw.getSamplesArray(c)+offset,count,scratch.getSamplesArray(c));
            engine->addBuffer(scratch,panLaw,postPan,inputMuted);
            scratch.zero();
            if(engine->mixToBuffer(scratch))
                std::fill_n(replacesInput.data()+offset,count,1);
            for(int c=0;c<2;++c)
                std::copy_n(scratch.getSamplesArray(c),count,monitor.getSamplesArray(c)+offset);
            renderedFrames+=count;
            const auto* left=scratch.getSamplesArray(0);
            const auto* right=scratch.getSamplesArray(1);
            int tail=0;
            while(tail<count && left[count-1-tail]==0.f && right[count-1-tail]==0.f)
                ++tail;
            trailingZeros=tail==count ? trailingZeros+tail : tail;
            offset+=count;
            g.now+=count;
            if(offset<frames && g.now==g.last && !bus.loopGrid(g,offset))break;
        }
    }
    void removeDryMonitor(audio::SamplesBuffer& input) {
        if(!rendered || source>=4)return;
        for(int c=0;c<2;++c){
            if((source==1 && c==1) || (source==2 && c==0))continue;
            auto* d=input.getSamplesArray(c);
            for(unsigned j=0;j<input.getFrameLenght();++j)
                if(replacesInput[j])d[j]=0.f;
        }
    }
    void sum(audio::SamplesBuffer& dst,bool send=false) {
        if(!rendered)return;
        for(int c=0;c<2;++c){
            auto* d=dst.getSamplesArray(c);
            const auto* src=monitor.getSamplesArray(c);
            for(unsigned j=0;j<dst.getFrameLenght();++j){
                if(send && replacesInput[j])d[j]=src[j];
                else d[j]+=src[j];
            }
        }
    }
};

struct DiagnosticSession {
    RoomLoop loops[2];
    FaderSettings prefs;
    StereoMeter meter, outputMeter;
    StereoMeter secondMeter;
    LocalFader secondFader, firstSend;
    std::atomic<bool> dualInput{false};
    int resumes = 0;
    EditorState* editor = nullptr;
    int argc = 1;
    char name[24] = "JamTaba VST3";
    char* argv[2] = {name, nullptr};
    std::unique_ptr<QApplication> app;
    std::unique_ptr<BridgePlugin> plugin;
    vst3room::Receive receive;
#ifdef __APPLE__
    std::unique_ptr<QMacNativeWidget> container;
#elif defined(__linux__)
    std::unique_ptr<QWindow> hostWindow;
#endif
    std::unique_ptr<MainWindowPlugin> preview;
    ~DiagnosticSession() { if (preview) { preview->detachMainController(); preview.reset(); } if (plugin) plugin->shutdown(); }
};
}
static std::mutex sessionMutex;
static DiagnosticSession* activeSession = nullptr;
static void initializeJamTabaResources() {
    Q_INIT_RESOURCE(jamtaba);
}
#ifdef __linux__
extern "C" void pumpLinuxEditor() {
    if (!qApp || QThread::currentThread() != qApp->thread()) return;
    QCoreApplication::processEvents(QEventLoop::AllEvents, 4);
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
}
#endif
static bool validHostView(HostView parent) {
#ifdef _WIN32
    return IsWindow(parent);
#elif defined(__linux__)
    return parent && qApp && QThread::currentThread() == qApp->thread()
           && QGuiApplication::platformName() == "xcb";
#else
    return parent && pthread_main_np();
#endif
}
static bool attachPreview(DiagnosticSession& session, HostView parent, int width, int height);
extern "C" void* openDiagnosticSession(int rate, void* owner) {
    trace32("open session Hz", rate);
    std::lock_guard<std::mutex> guard(sessionMutex);
    if (JamTabaPlugin::pluginIsInitialized()) return nullptr;
    auto session = std::unique_ptr<DiagnosticSession>(new DiagnosticSession);
#ifdef __APPLE__
    if (!pthread_main_np()) return nullptr;
    prepareMacQtHost();
#endif
    if (!QCoreApplication::instance()) session->app.reset(new QApplication(session->argc, session->argv));
    if (!qobject_cast<QApplication*>(QCoreApplication::instance()) ||
        QThread::currentThread() != QCoreApplication::instance()->thread()) return nullptr;
    trace32("Qt resources");
    initializeJamTabaResources();
    const QString root = QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)).absoluteFilePath("Jamtaba Classic");
    const auto ini = Vst3Profile::iniPath();
    if (!Vst3Profile::migrate(ini, QDir(root).absoluteFilePath("Vst3Plugin/Jamtaba64.json")))
        trace32("profile migration failed");
    if (!Configurator::getInstance()->setUpForVst3(QFileInfo(ini).absoluteDir())) return nullptr;
    session->receive.rate = rate;
    session->plugin.reset(new BridgePlugin);
    session->plugin->rate = rate;
    trace32("plugin init");
    session->plugin->initialize();
    if (!session->plugin->isRunning()) return nullptr;
    auto* c = session->plugin->getController();
    c->addInputTrackNode(new audio::LocalInputNode(c, 0, false));
    trace32("session ready");
    session->editor = &static_cast<BridgePlugin*>(owner)->editor;
    session->prefs.path = Configurator::getInstance()->getBaseDir().absoluteFilePath("Jamtaba64.json");
    bool mute = false;
    int pan = 0;
    const float musicQuality = session->prefs.loadMusicQuality(c->getEncodingQuality());
    if (musicQuality != c->getEncodingQuality()) c->setEncodingQuality(musicQuality);
    const int level = session->prefs.load(mute, pan);
    session->editor->master.position.store(session->prefs.loadMaster());
    session->editor->fader.pan.store(pan);
    session->editor->fader.boostDb.store(session->prefs.loadBoost());
    session->editor->fader.swapped.store(session->prefs.loadSwap());
    session->editor->fader.panMode.store(session->prefs.loadMode());
    session->editor->fader.muted.store(mute);
    if (level >= 0) {
        session->editor->sharedLevel.store(true);
        session->editor->fader.position.store(level);
    }
    trace32("fader JSON position", level);
    activeSession = session.release();
    auto* current = activeSession;
    auto pending = current->editor->attached;
    if (!pending.expired()) {
        // Run after activation. Qt drops this callback if the controller dies.
        QTimer::singleShot(0, c, [current, pending] {
            auto handle = pending.lock();
            if (!handle || current != activeSession ||
                current->editor->attached.lock() != handle)
                return;
            const bool ok = attachPreview(*current, handle->parent, handle->width, handle->height);
            trace32("preview reattached", ok ? 1 : 0);
        });
    }
    return activeSession;
}
// Count compatible restarts without touching the filesystem at Play.
extern "C" void noteSessionResume(void* p) {
    ++static_cast<DiagnosticSession*>(p)->resumes;
}
extern "C" void closeDiagnosticSession(void* p) {

    std::lock_guard<std::mutex> guard(sessionMutex);
    if (activeSession != p) return;
    trace32("session resumes", activeSession->resumes);
    trace32("session close");
    activeSession->prefs.flush();
    if (activeSession->preview) {
        auto& state = *activeSession->editor;
        if (auto field = activeSession->preview->findChild<QLineEdit*>("userNameLineEdit")) {
            state.username = field->text();
            state.hasUsername = true;
        }
        auto service = activeSession->plugin->getController()->getLoginService();
        if (service) {
            auto rooms = service->cachedPublicRooms();
            if (!rooms.isEmpty())
                state.rooms = rooms;
        }
    }
    activeSession = nullptr;
    delete static_cast<DiagnosticSession*>(p);
}
extern "C" bool processDiagnosticAudio(void* owner, const audio::SamplesBuffer* aux, audio::SamplesBuffer* in, audio::SamplesBuffer* out, audio::SamplesBuffer** cues, unsigned available, int rate, double bpm, double ppq, double barBeat, bool musical, bool playing, bool offline) {
    std::unique_lock<std::mutex> guard(sessionMutex, std::try_to_lock);
    if (!guard.owns_lock() || !activeSession || activeSession != owner || rate != activeSession->plugin->getSampleRate()) return false;
    auto* cue=cues[0]; // Temporary solo monitor until the output mix.
    auto& bus=activeSession->receive;
    bus.outputMask.store(available, std::memory_order_relaxed);
    bus.hostTempo=bpm;
    bus.hostMusic=musical;
    bus.hostPlaying=playing;
    bus.hostPpq=ppq;
    bus.offline=offline;
    activeSession->plugin->hostTempo=qRound(bpm);
    activeSession->plugin->playing=playing;
    activeSession->plugin->hostPosition=musical && bpm>=1 ?
        qRound(barBeat*60.*rate/bpm) : 0;
    // Route each send from untouched host samples. The output buffer is
    // scratch until the monitor mix is rendered below. No audio-thread allocation.
    auto& first=activeSession->editor->fader;
    auto& other=activeSession->secondFader;
    const int panLaw=first.panMode.load();
    const bool postFader=activeSession->plugin->getController()->getLooperPostFader();
    const bool dual=activeSession->dualInput.load();
    const bool inputSolo[] = {first.soloed.load() || bus.local[0].solo.load(),
                              dual && (other.soloed.load() || bus.local[1].solo.load())};
    const bool isolated=inputSolo[0] || inputSolo[1];
    const bool inputMute[] = {first.muted.load() || bus.local[0].mute.load(),
                              other.muted.load() || bus.local[1].mute.load()};
    for(int i=0;i<(dual?2:1);++i){
        auto& f=i?other:activeSession->firstSend;
        if(!i){
            f.position=first.position.load();f.pan=first.pan.load();
            f.boostDb=first.boostDb.load();f.swapped=first.swapped.load();
            f.muted=first.muted.load();f.soloed=first.soloed.load();
        }
        f.panMode=panLaw;
        const int route=qBound(0,bus.local[i].source.load(),15);
        const int source=route%4;
        const auto* pair=route>=4?aux:in;
        const int base=route>=4 ? (route/4-1)*2 : 0;
        const auto* l=pair->getSamplesArray(base);
        const auto* r=pair->getSamplesArray(base+1);
        auto* left=out->getSamplesArray(0);
        auto* right=out->getSamplesArray(1);
        const int n=in->getFrameLenght();
        for(int k=0;k<n;++k){
            const auto mono=source==1?l[k]:source==2?r[k]:.5f*(l[k]+r[k]);
            left[k]=source?mono:l[k];right[k]=source?mono:r[k];
        }
        auto& loop=activeSession->loops[i];
        loop.source=route;
        f.applyBoost(*out,rate);
        if (!postFader) loop.render(bus,*out,n,panLaw,false,inputMute[i]);
        f.applyFader(*out,rate);
        if (postFader) loop.render(bus,*out,n,panLaw,true,inputMute[i]);
        if(inputMute[i])out->zero();
        // Cue is empty until receive.mix. Stage only the selected dry monitors
        // here, leaving both room sends untouched by solo.
        if(inputSolo[i]){
            for(int c=0;c<2;++c){
                auto* dry=out->getSamplesArray(c);
                auto* selected=cue->getSamplesArray(c);
                for(int k=0;k<n;++k)
                    if(!loop.rendered || !loop.replacesInput[k])selected[k]+=dry[k];
            }
        }
        (i?activeSession->secondMeter:activeSession->meter).capture(*out);
        // The room send includes playback, but the local input meter must not.
        loop.sum(*out,true);
        bus.capture(left,right,n,i);
    }
    out->zero();
    activeSession->loops[0].removeDryMonitor(*in);
    if(dual)activeSession->loops[1].removeDryMonitor(*in);
    first.apply(*in,rate);


    activeSession->plugin->getController()->process(*in, *out, rate);
    const bool loopSolo=activeSession->loops[0].soloMonitor ||
                        (dual && activeSession->loops[1].soloMonitor);
    const bool localSolo=loopSolo || isolated;
    if(localSolo || inputMute[0])out->zero();
    if(isolated && !loopSolo)out->add(*cue);
    cue->zero();

    // As in 6d8371f1, sum main loops before receive and cue loops after
    // the click. Snapshot each destination once so a route switch cannot
    // duplicate or drop the block. Solo only gates monitoring, never capture.
    audio::SamplesBuffer* outputs[4]={out,cues[0],cues[1],cues[2]};
    float* channels[8];
    for(int pair=0;pair<4;++pair){
        if(!(available & (1u<<pair))) outputs[pair]=out;
        for(int c=0;c<2;++c) channels[2*pair+c]=outputs[pair]->getSamplesArray(c);
    }
    audio::SamplesBuffer* loopTargets[2]={};
    for(int i=0;i<(dual?2:1);++i){
        auto& loop=activeSession->loops[i];
        if(loopSolo ? !loop.soloMonitor : (isolated && !inputSolo[i]))continue;
        auto* target=outputs[loop.loopPair.load()];
        if(target!=out) loopTargets[i]=target;
        else loop.sum(*out);
    }
    // Keep the receive clock and decoding active even while monitoring a solo.
    if (out->getChannels() == 2)
        activeSession->receive.mix(channels,out->getFrameLenght(),panLaw,localSolo);
    for(int i=0;i<2;++i)
        if(loopTargets[i])activeSession->loops[i].sum(*loopTargets[i]);
    activeSession->editor->master.apply(*out, rate);
    activeSession->outputMeter.capture(*out);
    return true;
}


#ifdef _WIN32
extern "C" void* createQtEditorProbe(HostView parent, const wchar_t* status) {
    if (!qApp || QThread::currentThread() != qApp->thread() || !parent) return nullptr;
    auto label = std::unique_ptr<QLabel>(new QLabel(QStringLiteral("Qt widget embedded successfully\n") + QString::fromWCharArray(status)));
    label->setAlignment(Qt::AlignCenter);
    label->setWindowFlags(Qt::FramelessWindowHint);
    label->setAttribute(Qt::WA_NativeWindow);
    label->resize(420,100);
    HostView hwnd = reinterpret_cast<HostView>(label->winId());
    SetLastError(0);
    if (!SetParent(hwnd,parent) && GetLastError()!=0) return nullptr;
    SetWindowLongPtrW(hwnd,GWL_STYLE,(GetWindowLongPtrW(hwnd,GWL_STYLE)&~WS_POPUP)|WS_CHILD);
    label->show();
    SetWindowPos(hwnd,nullptr,0,0,420,100,SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
    return label.release();
}
#endif
extern "C" void destroyQtEditorProbe(void* p) {
    delete static_cast<QLabel*>(p);
}

// Only observe the local name field. Do not log user text or install a global hook.
class UsernameEvents final : public QObject {
public:
    explicit UsernameEvents(QLineEdit* field) : QObject(field) { field->installEventFilter(this); }
    bool eventFilter(QObject* obj, QEvent* e) override {
        auto field = static_cast<QLineEdit*>(obj);
        if (e->type() == QEvent::FocusIn || e->type() == QEvent::FocusOut)
            trace32("username focus", e->type() == QEvent::FocusIn);
        if (e->type() != QEvent::KeyPress && e->type() != QEvent::KeyRelease) return false;
        auto k = static_cast<QKeyEvent*>(e);
        if (k->key() == Qt::Key_Return || k->key() == Qt::Key_Enter || k->key() == Qt::Key_Space) {
            k->accept();
            if (e->type() == QEvent::KeyPress) {
                if (k->key() == Qt::Key_Space) field->insert("_");
                else field->clearFocus();
            }
            return true;
        }
        return false;
    }
};

static QLineEdit* focusedEditorText(void* p) {
    if (!p || !qApp || QThread::currentThread() != qApp->thread() ||
        !activeSession || !activeSession->preview ||
        activeSession->editor->attached.lock() != *static_cast<EditorHandle*>(p)) return nullptr;
    auto* focus = QApplication::focusWidget();
    auto* field = qobject_cast<QLineEdit*>(focus);
    if (!field && focus && focus->objectName() == "vst3VoteSpin")
        field = focus->findChild<QLineEdit*>("vst3VoteValue");
    if (!field || !field->isVisible() || !field->isEnabled() || field->isReadOnly() ||
        !activeSession->preview->isAncestorOf(field)) return nullptr;
    return (field->objectName() == "instrumentNameEditor" || field->objectName() == "outgoingChannel" ||
            field->objectName() == "outgoingChannel2" ||
            field->objectName() == "userNameLineEdit" || field->objectName() == "vst3RoomMessage" ||
            field->objectName() == "vst3PrivateMessage" || field->objectName() == "vst3VoteValue")
        ? field : nullptr;
}
extern "C" void finishUsernameEdit(void* p) {
    if (auto field = focusedEditorText(p)) field->clearFocus();
}
extern "C" bool usernameKey(void* p, unsigned ch, int vk, bool shift, bool ctrl) {
    auto field = focusedEditorText(p);
    if (!field) return false;
    int key = 0;
    QString text;
    switch (vk) {
    case VK_ESCAPE:
        if (field->objectName() != "instrumentNameEditor") return false;
        key = Qt::Key_Escape;
        break;
    case VK_BACK: key = Qt::Key_Backspace; break;
    case VK_RETURN: key = Qt::Key_Return; break;
    case VK_DELETE: key = Qt::Key_Delete; break;
    case VK_LEFT: key = Qt::Key_Left; break;
    case VK_RIGHT: key = Qt::Key_Right; break;
    case VK_HOME: key = Qt::Key_Home; break;
    case VK_END: key = Qt::Key_End; break;
    default:
        if (ch < 32 || ch > 126) return false;
        text = QString(QChar(static_cast<ushort>(ch)));
        key = text.at(0).toUpper().unicode();
        if (ctrl && !QStringLiteral("ACVXYZ").contains(QChar(static_cast<ushort>(key)))) return false;
    }
    Qt::KeyboardModifiers mods = Qt::NoModifier;
    if (shift) mods |= Qt::ShiftModifier;
    if (ctrl) mods |= Qt::ControlModifier;
    QKeyEvent event(QEvent::KeyPress, key, mods, text);
    QApplication::sendEvent(field, &event);
    return true;
}

static bool attachPreview(DiagnosticSession& session, HostView parent, int width, int height) {
    if (!qApp || QThread::currentThread()!=qApp->thread() || !validHostView(parent))
        return false;
    auto& preview = session.preview;
    if (!preview) {
        trace32("construct preview");
        preview.reset(new MainWindowPlugin(session.plugin->getController(), /*hostCanResize=*/true));
        preview->setProperty("vst3Receive", QVariant::fromValue(static_cast<void*>(&session.receive)));
        trace32("preview constructed");
        new PreviewTrace(preview.get());
        QJsonObject browserState;
        session.prefs.readRoot(browserState);
        auto* loopController=session.plugin->getController();
        const auto loopPrefs=browserState.value("vst3Looper").toObject();
        loopController->storeLooperPostFader(loopPrefs.value("postFader").toBool(true));
        loopController->storeLooperTimeStretch(loopPrefs.value("timeStretch").toBool(true));
        if(!loopPrefs.isEmpty()){
            loopController->storeLooperAudioEncodingFlag(loopPrefs.value("ogg").toBool());
            loopController->storeLooperBitDepth(loopPrefs.value("bits").toInt()==32?32:16);
            const auto folder=loopPrefs.value("folder").toString();
            if(!folder.isEmpty())loopController->storeLooperFolder(folder);
        }
        if(browserState.contains("loopLayers"))
            loopController->storeLooperPreferredLayerCount(qBound(1,browserState.value("loopLayers").toInt(),MAX_LOOP_LAYERS));
        if(browserState.contains("loopMode"))
            loopController->storeLooperPreferredMode(qBound(0,browserState.value("loopMode").toInt(),2));
        auto* layoutTimer = new QTimer(preview.get());
        layoutTimer->setSingleShot(true);
        QObject::connect(layoutTimer, &QTimer::timeout, preview.get(), [&session] { session.prefs.flushLayout(); });
        if (auto* directory = session.plugin->getController()->getLoginService()) {
            directory->setCockosOnlyForSession(browserState.value("vst3CockosOnly").toBool(false));
            directory->setProfilePicturesEnabled(browserState.value("vst3ProfilePictures").toBool(false));
        }
        preview->setProperty("roomPrefs", browserState.value("roomPrefs").toObject().toVariantMap());
        preview->saveRoomPrefs = [&session,layoutTimer](const QVariantMap& prefs) {
            session.prefs.pendingLayout.insert("roomPrefs", QJsonObject::fromVariantMap(prefs));
            layoutTimer->start(350);
        };
        preview->setProperty("vst3ListenUrls", browserState.value("vst3ListenUrls").toObject().toVariantMap());
        preview->setProperty("vst3MapCountryList", browserState.value("vst3MapCountryList").toBool(true));
        preview->setProperty("vst3Language", browserState.value("vst3Language").toString("en.qm"));
        const auto memory=browserState.value("vst3Remember").toObject();
        preview->setProperty("vst3Remember",memory.toVariantMap());
        if(!memory.value("local").toBool(true)){
            browserState.remove("vst3CompactInputs");browserState.remove("vst3ShowControls");
        }
        if(!memory.value("chat").toBool(true))browserState.remove("vst3ChatCollapsed");
        if(!memory.value("bottom").toBool(true))browserState.remove("vst3MasterHidden");
        preview->setProperty("vst3MasterHidden", browserState.value("vst3MasterHidden").toBool(false));
        preview->setProperty("vst3CompactInputs", browserState.value("vst3CompactInputs").toBool(false));
        preview->enableRoomBrowsingPreview(browserState.value("vst3ChatCollapsed").toBool(false),
            browserState.value("vst3ShowControls").toBool(true),
            [&session, layoutTimer](const QString& key, bool value) {
                session.prefs.pendingLayout.insert(key, value);
                layoutTimer->start(350);
            });
        // No standalone NinjamController runs in the VST3 room. Drive the
        // original editor with the same interval boundaries as Receive::mix.
        auto* loopTimer=new QTimer(preview.get());
        for(int i=0;i<2;++i){
            auto* strip=preview->findChild<QWidget*>(i?"secondInputStrip":"firstInputStrip");
            if(!strip)continue;
            auto* button=strip->findChild<QPushButton*>("buttonLooper");
            if(!button)continue;
            button->setEnabled(false);
            for(QWidget* parent=button->parentWidget();parent && parent!=strip;parent=parent->parentWidget())
                parent->setEnabled(true);
            auto prepare=[&session,i,loopController](audio::Looper* engine,const RoomLoop::Grid& g){
                auto& slot=session.loops[i];
                std::lock_guard<std::mutex> guard(slot.gate);
                const bool bpiOnly = slot.engine == engine && slot.generation == g.generation
                    && slot.bpm == g.bpm && slot.bpi != g.bpi;
                const bool stretch = slot.engine == engine && slot.generation == g.generation
                    && slot.bpm != g.bpm && loopController->getLooperTimeStretch();
                const uint oldFrames = engine->getIntervalLenght();
                if(slot.engine && !bpiOnly && !stretch)engine->stop();
                engine->setFadeRate(uint(loopController->getSampleRate()));
                engine->prepareHostCycle(uint(g.last-g.first));
                if(stretch)engine->changeTempo(slot.bpm,g.bpm,int(loopController->getSampleRate()),oldFrames);
                slot.renderedFrames=slot.trailingZeros=0;
                slot.lastSpan.store(0);
                slot.generation=g.generation;slot.edge=g.first;
                slot.bpm=g.bpm;slot.bpi=g.bpi;
                slot.engine=engine;
            };
            auto currentRoom=[window=preview.get(),&session,i]() -> QWidget* {
                if(i && !session.dualInput.load())return nullptr;
                auto* room=window->findChild<QWidget*>("vst3RoomPage");
                return room && room->property("loopRoomActive").toBool()?room:nullptr;
            };
            QObject::connect(button,&QPushButton::clicked,strip,[&session,i,currentRoom,prepare,loopController,layoutTimer,window=preview.get(),strip]{
                RoomLoop::Grid g;
                auto* room=currentRoom();
                if(!room || !session.receive.loopGrid(g))return;
                auto& slot=session.loops[i];
                if(slot.engine && slot.room!=room)slot.detach();
                if(!slot.window){
                    auto* editor=new LooperWindow(window,loopController);
                    slot.window=editor;slot.room=room;
                    const auto mode=static_cast<audio::Looper::Mode>(qBound(0,int(loopController->getLooperPreferedMode()),2));
                    auto* engine=new audio::Looper(mode,qBound(1,int(loopController->getLooperPreferedLayersCount()),MAX_LOOP_LAYERS));
                    engine->setParent(editor);
                    slot.retained=engine;
                    engine->enableHostGuard();
                    prepare(engine,g);
                    editor->setRoomGrid(g.bpm,g.bpi,uint(g.last-g.first),uint((g.now-g.first)*g.bpi/(g.last-g.first)));
                    editor->setLooper(engine);
                    const auto key = QStringLiteral("vst3LooperAux%1").arg(i);
                    QJsonObject saved;
                    session.prefs.readRoot(saved);
                    const auto value=session.prefs.pendingLayout.contains(key) ? session.prefs.pendingLayout.value(key) : saved.value(key);
                    const int pair=value.isBool() ? int(value.toBool()) : qBound(0,value.toInt(),3);
                    slot.loopPair.store(pair);
                    auto *output = editor->addOutputSelector();
                    output->addItems({QObject::tr("Stereo 1/2"), QObject::tr("Stereo 3/4"),
                                      QObject::tr("Stereo 5/6"), QObject::tr("Stereo 7/8")});
                    output->setCurrentIndex(pair);
                    outputSelector::followHost(output, session.receive.outputMask);
                    QObject::connect(output, QOverload<int>::of(&QComboBox::activated), editor,
                        [&session, i, key, layoutTimer](int index) {
                            session.loops[i].loopPair.store(index);
                            session.prefs.pendingLayout.insert(key, index);
                            layoutTimer->start(350);
                        });
                    editor->setTintColor(strip->palette().color(QPalette::WindowText));
                    auto save=[engine,layoutTimer,&session]{
                        session.prefs.pendingLayout.insert("loopMode",int(engine->getMode()));
                        session.prefs.pendingLayout.insert("loopLayers",int(engine->getLayers()));
                        layoutTimer->start(350);
                    };
                    QObject::connect(engine,&audio::Looper::modeChanged,editor,save);
                    QObject::connect(engine,&audio::Looper::maxLayersChanged,editor,save);
                }
                if(!slot.engine || slot.generation!=g.generation || slot.bpm!=g.bpm || slot.bpi!=g.bpi){
                    slot.room=room;
                    prepare(slot.retained.data(),g);
                    slot.window->setRoomGrid(g.bpm,g.bpi,uint(g.last-g.first),uint((g.now-g.first)*g.bpi/(g.last-g.first)));
                    slot.window->updateDrawings();
                }
                auto* name=strip->findChild<QLineEdit*>("stripName");
                slot.window->setWindowTitle(QObject::tr("Looper - %1").arg(name?name->text():QString::number(i+1)));
                slot.window->show();slot.window->raise();slot.window->activateWindow();
            });
            QObject::connect(loopTimer,&QTimer::timeout,button,[button,&session,i,currentRoom,prepare]{
                auto& slot=session.loops[i];
                auto* room=currentRoom();
                if(slot.engine && (!room || slot.room!=room))slot.detach();
                RoomLoop::Grid g;
                if(!room || !session.receive.loopGrid(g)){
                    button->setEnabled(false);
                    return;
                }
                button->setEnabled(true);
                if(!slot.engine)return;
                if(slot.generation!=g.generation || slot.bpm!=g.bpm || slot.bpi!=g.bpi)
                    prepare(slot.engine,g);
                if(slot.window->isVisible()){
                    const uint beat=uint((g.now-g.first)*g.bpi/(g.last-g.first));
                    slot.window->setRoomGrid(g.bpm,g.bpi,uint(g.last-g.first),beat);
                    slot.window->updateDrawings();
                    if(auto* label=slot.window->findChild<QLabel*>("loopNameLabel")){
                        const int span=slot.lastSpan.load();
                        label->setToolTip(span ? QObject::tr("Last interval: %1 frames at %2 Hz\nRendered: %3 frames\nTrailing zero frames before routing: %4")
                            .arg(span).arg(session.plugin->rate).arg(slot.lastRendered.load())
                            .arg(slot.lastZeros.load()) : QString());
                    }
                }
            });
        }
        loopTimer->start(40);
        // The preview does not start the standalone GUI timer. Sample system
        // status independently of the audio callback and meter refresh rate.
        if (auto* status = preview->findChild<QLabel*>("labelPerformanceMonitor")) {
            auto* poll = new QTimer(status);
            poll->setInterval(2000);
            auto refreshStatus = [status] {
                if (!status->window()->isVisible()) return;
                QString message;
#ifdef _WIN32
                MEMORYSTATUSEX memory{};
                memory.dwLength = sizeof(memory);
                if (GlobalMemoryStatusEx(&memory) && memory.ullTotalPhys) {
                    const auto used = 100 - memory.ullAvailPhys * 100 / memory.ullTotalPhys;
                    if (used > 60)
                        message = QStringLiteral("MEM: %1%").arg(int(used));
                }
                SYSTEM_POWER_STATUS power{};
                if (GetSystemPowerStatus(&power) && power.BatteryLifePercent <= 100
                    && !(power.BatteryFlag & 128)) {
                    if (!message.isEmpty()) message += QLatin1Char(' ');
                    message += QStringLiteral("BAT: %1%").arg(int(power.BatteryLifePercent));
                }
#endif
                if (status->text() != message) status->setText(message);
                status->setVisible(!message.isEmpty());
            };
            QObject::connect(poll, &QTimer::timeout, status, refreshStatus);
            QTimer::singleShot(0, status, refreshStatus);
            poll->start();
        }
        if (auto* slider = preview->findChild<AudioSlider*>("levelSlider")) {
            slider->setPreviewMeter(true);
            slider->setStereo(true);
            slider->setFocusPolicy(Qt::NoFocus);
            auto* position = &session.editor->fader.position;
            auto sync = [slider, position] {
                const QSignalBlocker blocked(slider);
                slider->setValue(position->load());
                QMetaObject::invokeMethod(slider, "updateToolTipValue", Qt::DirectConnection);
            };
            sync();
            auto* saveTimer = new QTimer(slider);
            saveTimer->setSingleShot(true);
            auto* meterTimer = new QTimer(slider);
            meterTimer->setObjectName("meterRefreshTimer");
            meterTimer->setProperty("rateHz", session.prefs.loadRate());
            meterTimer->setInterval(1000 / meterTimer->property("rateHz").toInt());
            auto* fader = &session.editor->fader;
            if (auto* bar = preview->findChild<QMenuBar*>("menuBar")) {
                auto* original = bar->findChild<QMenu*>("menuPreferences");
                if (original) {
                    for (auto* item : bar->actions()) item->setEnabled(false);
                    auto* prefsMenu = new QMenu(original->title(), bar);
                    bar->insertMenu(original->menuAction(), prefsMenu);
                    original->menuAction()->setVisible(false);
                    bar->setEnabled(true);
                    auto* audio = prefsMenu->addAction("Audio...");
                    auto* dialog = new QDialog(preview.get());
                    ::Ui::PreferencesDialog form;
                    form.setupUi(dialog);
                    dialog->setObjectName("vst3Preferences");
                    dialog->setWindowTitle("Jamtaba Classic Preferences");
                    dialog->setWindowFlag(Qt::WindowContextHelpButtonHint, false);
                    // The DAW owns device settings. Expose only restored plugin controls.
                    form.prefsTab->removeTab(form.prefsTab->indexOf(form.tabRecording));
                    form.prefsTab->removeTab(form.prefsTab->indexOf(form.tabLooper));
                    form.prefsTab->removeTab(form.prefsTab->indexOf(form.tabRemember));
                    while (form.prefsTab->count()) {
                        QWidget* page = form.prefsTab->widget(0);
                        form.prefsTab->removeTab(0);
                        delete page;
                    }
                    auto* page = new QWidget;
                    page->setObjectName("tabAudio");
                    auto* layout = new QFormLayout(page);
                    layout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
                    layout->setRowWrapPolicy(QFormLayout::WrapLongRows);
                    auto* modes = new QComboBox(page);
                    modes->setObjectName("localPanLaw");
                    modes->setAccessibleName("Pan law");
                    modes->setToolTip("Applies to inputs, metronome and looper slots.");
                    modes->addItem("Original JamTaba (-3 dB center)");
                    modes->addItem("Equal power compensated (0 dB center)");
                    modes->setItemData(1, "+3 dB at the extremes", Qt::ToolTipRole);
                    modes->addItem("Stereo balance (0 dB center, no boost)");
                    layout->addRow("Pan law:", modes);
                    auto* rate = new QComboBox(page);
                    rate->setObjectName("meterRate");
                    rate->setAccessibleName("Meter refresh rate");
                    rate->setMaxVisibleItems(10);
                    for (int hz = 10; hz <= 60; hz += 10)
                        rate->addItem(QString::number(hz) + " Hz", hz);
                    rate->setToolTip("Local and master meters only. Default 30 Hz.");
                    layout->addRow("Meter refresh rate:", rate);
                    auto* quality = new QComboBox(page);
                    quality->setObjectName("comboBoxEncoderQuality");
                    quality->setAccessibleName("Encoder quality");
                    quality->setToolTip("Estimated stereo audio at 44.1 or 48 kHz. Rates vary with content, channels and sample rate. Network overhead is extra.");
                    quality->addItem("Low (~45 kbps)", vorbis::EncoderQualityLow);
                    quality->addItem("Normal (~64 kbps, default)", vorbis::EncoderQualityNormal);
                    quality->addItem("High (~112 kbps)", vorbis::EncoderQualityHigh);
                    quality->addItem("Highest (~320 kbps)", 0.9f);
                    quality->setItemData(3, "Stereo at 44.1 or 48 kHz. Actual rates can be higher, especially at 96 kHz.", Qt::ToolTipRole);
                    layout->addRow("Encoder quality:", quality);
                    form.prefsTab->addTab(page, "Audio");
                    auto* displayPage = new QWidget;
                    displayPage->setObjectName("tabInterface");
                    displayPage->setAttribute(Qt::WA_StyledBackground);
                    auto* displayLayout = new QVBoxLayout(displayPage);
                    auto* countryList = new QCheckBox("Show country list when hovering over room maps", displayPage);
                    countryList->setObjectName("vst3MapCountryList");
                    countryList->setToolTip("Individual country markers always show their tooltips.");
                    displayLayout->addWidget(countryList);
                    auto* pictures = new QCheckBox("Show musician profile pictures", displayPage);
                    pictures->setToolTip("Download public profile pictures from Ninbot for maps and room tracks.");
                    displayLayout->addWidget(pictures);
                    auto* pictureStatus = new QLabel(displayPage);
                    pictureStatus->setTextFormat(Qt::PlainText);
                    pictureStatus->setWordWrap(true);
                    pictureStatus->setMinimumHeight(2 * pictureStatus->fontMetrics().height());
                    displayLayout->addWidget(pictureStatus);
                    auto* pictureTimer = new QTimer(displayPage);
                    pictureTimer->setInterval(1000);
                    QObject::connect(dialog, &QDialog::finished, pictureTimer, &QTimer::stop);
                    auto* cockosOnly = new QCheckBox("Use Cockos room list", displayPage);
                    cockosOnly->setToolTip("Refresh Cockos every 60 seconds in the lobby. Automatic Cockos fallback refreshes every 30 seconds. Uncheck to retry Ninbot. This preference is saved.");
                    displayLayout->addWidget(cockosOnly);
                    auto* retryPictures = new QPushButton("Retry missing pictures", displayPage);
                    retryPictures->setAutoDefault(false);
                    displayLayout->insertWidget(displayLayout->indexOf(cockosOnly), retryPictures);
                    auto refreshPictureStatus = [retryPictures, pictures, cockosOnly, pictureStatus, &session] {
                        auto* directory = session.plugin->getController()->getLoginService();
                        pictures->setEnabled(directory && !cockosOnly->isChecked());
                        retryPictures->setVisible(pictures->isEnabled() && pictures->isChecked() &&
                                                  directory && directory->canRetryPictures());
                        if (cockosOnly->isChecked())
                            pictureStatus->setText("Cockos has no pictures. Uncheck the Cockos option and click OK to retry Ninbot.");
                        else if (directory && pictures->isChecked() != directory->profilePicturesEnabled())
                            pictureStatus->setText("Click OK to apply the picture setting.");
                        else
                            pictureStatus->setText(directory ? directory->avatarStatus() : QString());
                    };
                    QObject::connect(retryPictures, &QPushButton::clicked, displayPage, [&session, refreshPictureStatus] {
                        if (auto* service = session.plugin->getController()->getLoginService())
                            service->retryPictures();
                        refreshPictureStatus();
                    });
                    QObject::connect(pictureTimer, &QTimer::timeout, displayPage, refreshPictureStatus);
                    QObject::connect(cockosOnly, &QCheckBox::toggled, displayPage, refreshPictureStatus);
                    QObject::connect(pictures, &QCheckBox::toggled, displayPage, refreshPictureStatus);
                    displayLayout->addStretch();
                    displayLayout->addSpacing(8);
                    auto* videoDivider = new QFrame(displayPage);
                    videoDivider->setFrameShape(QFrame::HLine);
                    videoDivider->setFrameShadow(QFrame::Sunken);
                    displayLayout->addWidget(videoDivider);
                    auto* videoSupport = new QCheckBox("Enable video support", displayPage);
                    videoSupport->setToolTip("Disable camera sharing and video reception. Leave the room to change this setting.");
                    displayLayout->addWidget(videoSupport);
                    form.prefsTab->addTab(displayPage, "Interface");
                    auto* listenPage = new QWidget;
                    listenPage->setObjectName("tabListen");
                    listenPage->setAttribute(Qt::WA_StyledBackground);
                    auto* listenForm = new QFormLayout(listenPage);
                    auto* servers = new QComboBox(listenPage);
                    servers->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
                    auto* advertised = new QLineEdit(listenPage);
                    advertised->setReadOnly(true);
                    auto* manual = new QLineEdit(listenPage);
                    manual->setClearButtonEnabled(true);
                    manual->setPlaceholderText("Leave blank to use the automatic URL");
                    auto* resetUrl = new QPushButton("Use automatic URL", listenPage);
                    auto* hint = new QLabel("Enter a direct MP3 stream URL. Changes apply the next time you click Listen.", listenPage);
                    hint->setWordWrap(true);
                    listenForm->addRow("Room", servers);
                    auto* sourceLabel = new QLabel("Automatic URL", listenPage);
                    listenForm->addRow(sourceLabel, advertised);
                    listenForm->addRow("Listen URL", manual);
                    auto* actions = new QHBoxLayout;
                    auto* testUrl = new QPushButton("Test Listen URL", listenPage);
                    testUrl->setAutoDefault(false);
                    testUrl->setToolTip("Check your custom stream without playing or saving it.");
                    actions->addWidget(testUrl);
                    actions->addWidget(resetUrl);
                    listenForm->addRow(actions);
                    hint->setTextFormat(Qt::PlainText);
                    auto* probe = new ListenUrlCheck(hint, testUrl);
                    QObject::connect(testUrl, &QPushButton::clicked, probe, [probe, manual, advertised] {
                        probe->start(manual->text().trimmed().isEmpty() ? advertised->text() : manual->text());
                    });
                    QObject::connect(dialog, &QDialog::finished, probe, [probe] { probe->cancel(); });
                    listenForm->addRow(hint);
                    form.prefsTab->addTab(listenPage, "Listen");
                    auto* listenAction = prefsMenu->addAction("Listen...");
                    const auto normalHint = hint->text();
                    auto clearCheck = [probe, manual, advertised, testUrl, hint, normalHint] {
                        probe->cancel();
                        testUrl->setEnabled(!manual->text().trimmed().isEmpty() || !advertised->text().trimmed().isEmpty());
                        hint->setText(normalHint);
                    };
                    QObject::connect(manual, &QLineEdit::textChanged, probe, clearCheck);
                    auto showUrl = [servers, advertised, manual, resetUrl, clearCheck, sourceLabel](int index) {
                        advertised->setText(servers->itemData(index).toString());
                        sourceLabel->setText(servers->itemData(index, Qt::UserRole + 2).toBool() ? "Saved Ninbot URL" : "Directory URL");
                        clearCheck();
                        manual->setEnabled(index >= 0);
                        resetUrl->setEnabled(index >= 0);
                        manual->setText(servers->itemData(index, Qt::UserRole + 1).toString());
                    };
                    QObject::connect(servers, static_cast<void(QComboBox::*)(int)>(&QComboBox::currentIndexChanged), dialog, showUrl);
                    QObject::connect(manual, &QLineEdit::textEdited, dialog, [servers](const QString& text) {
                        servers->setItemData(servers->currentIndex(), text, Qt::UserRole + 1);
                    });
                    QObject::connect(resetUrl, &QPushButton::clicked, dialog, [manual, servers] {
                        servers->setItemData(servers->currentIndex(), QString(), Qt::UserRole + 1);
                        manual->clear();
                    });
                    auto loadUrls = [servers, showUrl, hint, normalHint, window = preview.get(), &session] {
                        const QSignalBlocker block(servers);
                        servers->clear();
                        const auto saved = window->property("vst3ListenUrls").toMap();
                        QMap<QString, QString> urls;
                        QStringList cachedKeys;
                        if (auto* service = session.plugin->getController()->getLoginService())
                            for (const auto& room : service->cachedPublicRooms()) {
                                const auto key = room.getUniqueName().toLower();
                                urls.insert(key, room.getStreamUrl());
                                if (room.hasCachedStream()) cachedKeys.append(key);
                            }
                        for (const auto& key : saved.keys())
                            if (!urls.contains(key)) urls.insert(key, QString());
                        for (auto it = urls.cbegin(); it != urls.cend(); ++it) {
                            servers->addItem(it.key(), it.value());
                            servers->setItemData(servers->count()-1, cachedKeys.contains(it.key()), Qt::UserRole + 2);
                            servers->setItemData(servers->count()-1, saved.value(it.key()), Qt::UserRole + 1);
                        }
                        showUrl(servers->currentIndex());
                        hint->setText(urls.isEmpty() ? "No rooms yet. Reopen Preferences after the list loads." : normalHint);
                    };
                    auto* displayAction = prefsMenu->addAction("Interface...");
                    auto* metroAction=prefsMenu->addAction(QCoreApplication::translate("MainFrameClass","Metronome..."));
                    auto* loopAction=prefsMenu->addAction(QCoreApplication::translate("MainFrameClass","Looper..."));
                    auto* metroPage=new QWidget;
                    metroPage->setObjectName("tabVst3Metronome");
                    metroPage->setAttribute(Qt::WA_StyledBackground);
                    auto* metroForm=new QFormLayout(metroPage);
                    auto* sound=new QComboBox;
                    sound->addItem("Classic",QString());
                    for(QString name:QStringList{"Default","Clave","Ninjam","TicToc","Snap"})sound->addItem(name,name);
                    auto* firstLevel=new QSpinBox;
                    firstLevel->setRange(0,200);firstLevel->setSuffix("%");
                    metroForm->addRow(QObject::tr("Metronome sound"),sound);
                    metroForm->addRow(QObject::tr("First beat"),firstLevel);
                    form.prefsTab->addTab(metroPage,QObject::tr("Metronome"));
                    form.prefsTab->addTab(form.tabLooper,QObject::tr("Looper"));
                    auto* recordingAction=prefsMenu->addAction(QObject::tr("Recording..."));
                    auto* recordingPage=form.tabRecording;
                    auto* recordClips=form.recordingCheckBox;
                    auto* recordPath=form.recordPathLineEdit;
                    recordingPage->setAttribute(Qt::WA_StyledBackground);
                    form.lblJamDirectoryName->hide(); // ClipSession uses timestamped folders.
                    recordClips->setText(QObject::tr("Record music channels as Ogg clips and clipsort.log"));
                    form.prefsTab->addTab(recordingPage,QObject::tr("Recording"));
                    QObject::connect(form.browseRecPathButton,&QPushButton::clicked,dialog,[dialog,recordPath]{
                        const auto dir=QFileDialog::getExistingDirectory(dialog,QObject::tr("Recording folder"),recordPath->text());
                        if(!dir.isEmpty()) recordPath->setText(dir);
                    });
                    form.prefsTab->addTab(form.tabRemember,QObject::tr("Remember"));
                    auto* rememberAction=prefsMenu->addAction(QObject::tr("Remember..."));
                    const QMap<QString,QCheckBox*> choices{
                        {"volume",form.checkBoxRememberLevel},{"pan",form.checkBoxRememberPan},
                        {"trim",form.checkBoxRememberBoost},{"cut",form.checkBoxRememberLowCut},
                        {"mute",form.checkBoxRememberMute},{"local",form.checkBoxRememberLocalChannels},
                        {"bottom",form.checkBoxRememberBottomSection},{"chat",form.checkBoxRememberChatSection}};
                    auto* folder=form.lineEditLoopsFolder;
                    auto* postFaderBox=form.checkBoxLooperPostFader;
                    auto* stretchBox=form.checkBoxLooperTimeStretch;
                    auto* ogg=form.radioButtonLooperOggEncoding;
                    auto* wav=form.radioButtonWaveFile;
                    auto* bits=form.comboBoxBitRate;
                    bits->clear();bits->addItem("16 bits",16);bits->addItem("32 bits",32);
                    QObject::connect(wav,&QRadioButton::toggled,bits,&QWidget::setEnabled);
                    QObject::connect(wav,&QRadioButton::toggled,form.labelBitRate,&QWidget::setEnabled);
                    QObject::connect(form.loopsFolderBrowseButton,&QPushButton::clicked,dialog,[dialog,folder]{
                        auto chosen=QFileDialog::getExistingDirectory(dialog,QObject::tr("Loops folder"),folder->text());
                        if(!chosen.isEmpty())folder->setText(chosen);
                    });
                    auto loadExtras=[=,window=preview.get()]{
                        const auto memory=window->property("vst3Remember").toMap();
                        for(auto it=choices.cbegin();it!=choices.cend();++it)
                            it.value()->setChecked(memory.value(it.key(),true).toBool());
                        folder->setText(loopController->getSettings().getLooperSavePath());
                        postFaderBox->setChecked(loopController->getLooperPostFader());
                        stretchBox->setChecked(loopController->getLooperTimeStretch());
                        ogg->setChecked(loopController->getLooperAudioEncodingFlag());
                        wav->setChecked(!ogg->isChecked());
                        bits->setEnabled(wav->isChecked());
                        bits->setCurrentIndex(loopController->getLooperBitDepth()==32?1:0);
                        const auto prefs=window->property("roomPrefs").toMap();
                        recordClips->setChecked(prefs.value("recordClips",false).toBool());
                        recordClips->setProperty("opened",recordClips->isChecked());
                        recordPath->setText(prefs.value("clipFolder",QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)
                                                       + "/Jamtaba Classic/Jams").toString());
                        recordPath->setProperty("opened",recordPath->text());
                        sound->setCurrentIndex(qMax(0,sound->findData(prefs.value("clickKit").toString())));
                        firstLevel->setValue(prefs.value("firstLevel",100).toInt());
                        sound->setProperty("opened",sound->currentIndex());
                        firstLevel->setProperty("opened",firstLevel->value());
                    };
                    auto* cancel = new QPushButton("Cancel", dialog);
                    form.bottomLayout->addWidget(cancel);
                    form.okButton->setText("OK");
                    form.okButton->setAccessibleDescription("Apply audio preferences");
                    form.okButton->setDefault(true);
                    auto refreshLabels = [original, prefsMenu, audio, dialog, tabs = form.prefsTab,
                                          layout, quality, ok = form.okButton, cancel] {
                        prefsMenu->setTitle(original->title());
                        audio->setText(QCoreApplication::translate("MainFrameClass", "Audio ..."));
                        dialog->setWindowTitle("Jamtaba Classic " + original->title());
                        tabs->setTabText(0, QCoreApplication::translate("PreferencesDialog", "Audio"));
                        if (auto* label = qobject_cast<QLabel*>(layout->labelForField(quality)))
                            label->setText(QCoreApplication::translate("PreferencesDialog", "Encoder quality:"));
                        ok->setText(QCoreApplication::translate("PrivateServerDialog", "OK"));
                        cancel->setText(QCoreApplication::translate("QPlatformTheme", "Cancel"));
                    };
                    refreshLabels();
                    if (auto* languages = bar->findChild<QActionGroup*>("vst3Languages")) {
                        auto* menu = bar->findChild<QMenu*>("menuLanguage");
                        if (menu && !languages->actions().isEmpty()) {
                            menu->setEnabled(true);
                            menu->menuAction()->setEnabled(true);
                            QObject::connect(languages, &QActionGroup::triggered, dialog,
                                [refreshLabels, &session, layoutTimer, window = preview.get()](QAction* item) {
                                    if (window->property("vst3Language").toString() != item->data().toString()) return;
                                    refreshLabels();
                                    session.prefs.pendingLayout.insert("vst3Language", item->data().toString());
                                    layoutTimer->start(350);
                                });
                        }
                    }
                    QObject::connect(cancel, &QPushButton::clicked, dialog, &QDialog::reject);
                    QObject::connect(form.okButton, &QPushButton::clicked, dialog,
                        [dialog, servers, hint, manual, tabs = form.prefsTab, listenPage, window = preview.get(), &session, layoutTimer, folder, bits, ogg, postFaderBox, stretchBox, loopController, sound, firstLevel, recordingPage, recordClips, recordPath] {
                        QVariantMap urls;
                        for (int i = 0; i < servers->count(); ++i) {
                            const auto text = servers->itemData(i, Qt::UserRole + 1).toString().trimmed();
                            if (text.isEmpty()) continue;
                            const QUrl url(text, QUrl::StrictMode);
                            if (!validListenUrl(url)) {
                                tabs->setCurrentWidget(listenPage);
                                servers->setCurrentIndex(i);
                                hint->setText("Use an HTTP or HTTPS stream URL without login credentials.");
                                manual->setFocus();
                                return;
                            }
                            urls.insert(servers->itemText(i), text);
                        }
                        if (urls != window->property("vst3ListenUrls").toMap()) {
                            window->setProperty("vst3ListenUrls", urls);
                            session.prefs.pendingLayout.insert("vst3ListenUrls", QJsonObject::fromVariantMap(urls));
                            layoutTimer->start(350);
                            window->restoreCachedPublicRooms();
                        }
                        const QString path=folder->text().trimmed();
                        if(path!=loopController->getSettings().getLooperSavePath() &&
                           (path.isEmpty() || !QDir::isAbsolutePath(path) || !QDir().mkpath(path) || !QFileInfo(path).isWritable())){
                            tabs->setCurrentIndex(4);
                            QMessageBox::warning(dialog,QObject::tr("Looper"),QObject::tr("Choose a writable loops folder."));
                            return;
                        }
                        const QString dir=recordPath->text().trimmed();
                        const bool enabled=recordClips->isChecked();
                        const bool moved=dir!=recordPath->property("opened").toString();
                        if((moved || (enabled && !recordClips->property("opened").toBool())) && (!QDir::isAbsolutePath(dir) || !QDir().mkpath(dir) || !QFileInfo(dir).isWritable())){
                            tabs->setCurrentWidget(recordingPage);
                            QMessageBox::warning(dialog,QObject::tr("Recording"),QObject::tr("Choose a writable recording folder."));
                            return;
                        }
                        loopController->storeLooperFolder(path);
                        loopController->storeLooperPostFader(postFaderBox->isChecked());
                        loopController->storeLooperTimeStretch(stretchBox->isChecked());
                        loopController->storeLooperAudioEncodingFlag(ogg->isChecked());
                        loopController->storeLooperBitDepth(bits->currentData().toInt());
                        session.prefs.pendingLayout.insert("vst3Looper",QJsonObject{{"timeStretch",stretchBox->isChecked()},{"postFader",postFaderBox->isChecked()},{"folder",path},{"ogg",ogg->isChecked()},{"bits",bits->currentData().toInt()}});
                        auto prefs=window->property("roomPrefs").toMap();
                        auto* room=window->findChild<QWidget*>("vst3RoomPage");
                        if(sound->currentIndex()!=sound->property("opened").toInt()){
                            auto* kit=room?room->findChild<QComboBox*>("roomClickKit"):nullptr;
                            if(kit)kit->setCurrentIndex(sound->currentIndex());
                            else prefs["clickKit"]=sound->currentData();
                        }
                        if(firstLevel->value()!=firstLevel->property("opened").toInt()){
                            auto* level=room?room->findChild<QSpinBox*>("roomFirstLevel"):nullptr;
                            if(level)level->setValue(firstLevel->value());
                            else prefs["firstLevel"]=firstLevel->value();
                        }
                        if(moved || enabled!=prefs.value("recordClips",false).toBool()){
                            prefs["recordClips"]=enabled;
                            prefs["clipFolder"]=dir;
                            if(room) window->hostRecordingChanged(enabled,dir);
                        }
                        if(!room){window->setProperty("roomPrefs",prefs);session.prefs.pendingLayout.insert("roomPrefs",QJsonObject::fromVariantMap(prefs));}
                        layoutTimer->start(350);
                        dialog->accept();
                    });
                    auto openPrefs = [loadExtras, refreshPictureStatus, pictureTimer, loadUrls, dialog, modes, fader, rate, meterTimer, quality, &session,
                                      videoSupport, countryList, pictures, cockosOnly, window = preview.get(), tabs = form.prefsTab](int tab) {
                        tabs->setCurrentIndex(tab);
                        if (!dialog->isVisible()) {
                            loadExtras();
                            videoSupport->setChecked(window->videoSupportEnabled());
                            videoSupport->setEnabled(window->canChangeVideoSupport());
                            countryList->setChecked(window->property("vst3MapCountryList").toBool());
                            loadUrls();
                            auto* directory = session.plugin->getController()->getLoginService();
                            pictureTimer->start();
                            pictures->setEnabled(directory != nullptr);
                            pictures->setChecked(directory && directory->profilePicturesEnabled());
                            cockosOnly->setEnabled(directory != nullptr);
                            cockosOnly->setChecked(directory && directory->cockosOnlyForSession());
                            refreshPictureStatus();
                            const float current = session.plugin->getController()->getEncodingQuality();
                            if (quality->count() > 4) quality->removeItem(4);
                            int selected = 0;
                            while (selected < 4 && quality->itemData(selected).toFloat() != current) ++selected;
                            if (selected == 4)
                                quality->addItem(QString("Custom (%1)").arg(current, 0, 'g', 7), current);
                            quality->setCurrentIndex(selected);
                            quality->setProperty("openingIndex", selected);
                            // Retain a legacy setting until the user explicitly selects a preset.
                            const int currentHz = meterTimer->property("rateHz").toInt();
                            if (rate->count() > 6) rate->removeItem(6);
                            if (rate->findData(currentHz) < 0)
                                rate->addItem(QString("Custom (%1 Hz)").arg(currentHz), currentHz);
                            rate->setCurrentIndex(rate->findData(currentHz));
                            modes->setCurrentIndex(fader->panMode.load());
                            dialog->adjustSize();
                            dialog->open();
                        }
                        dialog->raise();
                        dialog->activateWindow();
                    };
                    QObject::connect(metroAction,&QAction::triggered,dialog,[openPrefs]{openPrefs(3);});
                    QObject::connect(recordingAction,&QAction::triggered,dialog,[openPrefs]{openPrefs(5);});
                    QObject::connect(rememberAction,&QAction::triggered,dialog,[openPrefs]{openPrefs(6);});
                    QObject::connect(dialog,&QDialog::accepted,dialog,[choices,window=preview.get(),&session,layoutTimer]{
                        QVariantMap memory;
                        for(auto it=choices.cbegin();it!=choices.cend();++it)memory.insert(it.key(),it.value()->isChecked());
                        window->setProperty("vst3Remember",memory);
                        if(auto* room=window->findChild<QWidget*>("vst3RoomPage"))room->setProperty("vst3Remember",memory);
                        session.prefs.pendingLayout.insert("vst3Remember",QJsonObject::fromVariantMap(memory));
                        layoutTimer->start(350);
                    });
                    QObject::connect(loopAction,&QAction::triggered,dialog,[openPrefs]{openPrefs(4);});
                    QObject::connect(audio, &QAction::triggered, dialog, [openPrefs] { openPrefs(0); });
                    QObject::connect(listenAction, &QAction::triggered, dialog, [openPrefs] { openPrefs(2); });
                    auto* editListen = new QAction(preview.get());
                    editListen->setObjectName("vst3EditListenUrl");
                    QObject::connect(editListen, &QAction::triggered, dialog, [openPrefs, servers, editListen, manual] {
                        openPrefs(2);
                        const auto key = editListen->data().toString();
                        int index = servers->findText(key);
                        if (index < 0) { servers->addItem(key); index = servers->count()-1; }
                        servers->setCurrentIndex(index);
                        manual->setFocus();
                    });
                    QObject::connect(displayAction, &QAction::triggered, dialog, [openPrefs] { openPrefs(1); });
                    QObject::connect(dialog, &QDialog::accepted, dialog, [videoSupport, countryList, pictures, cockosOnly, window = preview.get(), &session, layoutTimer] {
                        if (auto* directory = session.plugin->getController()->getLoginService()) {
                            if (cockosOnly->isChecked() != directory->cockosOnlyForSession()) {
                                directory->setCockosOnlyForSession(cockosOnly->isChecked());
                                session.prefs.pendingLayout.insert("vst3CockosOnly", cockosOnly->isChecked());
                            }
                            if (pictures->isChecked() != directory->profilePicturesEnabled()) {
                                directory->setProfilePicturesEnabled(pictures->isChecked());
                                session.prefs.pendingLayout.insert("vst3ProfilePictures", pictures->isChecked());
                            }
                        }
                        window->setVideoSupportEnabled(videoSupport->isChecked());
                        const bool enabled = countryList->isChecked();
                        if (enabled != window->property("vst3MapCountryList").toBool()) {
                            window->setProperty("vst3MapCountryList", enabled);
                            session.prefs.pendingLayout.insert("vst3MapCountryList", enabled);
                        }
                        if (!session.prefs.flushLayout()) {
                            qWarning("Could not save VST3 browser preferences, retrying");
                            layoutTimer->start(350);
                        }
                    });
                    QObject::connect(dialog, &QDialog::accepted, saveTimer, [modes, fader, saveTimer, &session, rate, meterTimer, quality] {
                        const int chosen = quality->currentIndex();
                        if (chosen >= 0 && chosen < 4 && chosen != quality->property("openingIndex").toInt()) {
                            const float value = quality->currentData().toFloat();
                            session.plugin->getController()->setEncodingQuality(value);
                            session.prefs.pendingQuality = value;
                            session.prefs.qualityDirty = true;
                            saveTimer->start(350);
                        }
                        const int hz = rate->currentData().toInt();
                        if (hz >= 10 && hz <= 60 && hz != meterTimer->property("rateHz").toInt()) {
                            meterTimer->setProperty("rateHz", hz);
                            meterTimer->setInterval(1000 / hz);
                            session.prefs.pendingRate = hz;
                            saveTimer->start(350);
                        }
                        const int mode = modes->currentIndex();
                        if (mode < 0 || mode == fader->panMode.load()) return;
                        fader->panMode.store(mode);
                        session.prefs.pendingMode = mode;
                        session.prefs.modeDirty = true;
                        saveTimer->start(350);
                    });
                }
                // MainWindow already owns the exclusive actions and applies them
                // before this connection runs. Leave fullscreen disabled in the host.
                // The host may cache the FX name across binary replacements.
                preview->setProperty("vst3BuildLabel", QStringLiteral("Jamtaba Classic V1.2 Build 64 (VST3)"));
                if (auto* help = bar->findChild<QMenu*>("menuHelp")) {
                    if (auto* version = preview->findChild<QAction*>("actionCurrentVersion")) {
                        help->setEnabled(true);
                        help->menuAction()->setEnabled(true);
                        version->setEnabled(true);
                        for (const char* name : {"actionWiki", "actionUsersManual", "actionReportBugs"})
                            if (auto* link = preview->findChild<QAction*>(name)) link->setEnabled(true);
                    }
                }
                if (auto* ninjam = bar->findChild<QMenu*>("menuNinjam")) {
                    ninjam->setEnabled(true);
                    ninjam->menuAction()->setEnabled(true);
                    for (const char* name : {"actionNinjam_community_forum", "actionNinjam_Official_Site", "actionConnectWithPrivateServer", "actionHostPrivateServer"})
                        if (auto* link = preview->findChild<QAction*>(name)) link->setEnabled(true);
                }
                auto* view = bar->findChild<QMenu*>("menuView");
                auto* meters = bar->findChild<QMenu*>("menuMetering");
                if (view && meters) {
                    view->setEnabled(true);
                    view->menuAction()->setEnabled(true);
                    // Also reachable when the directory returned no room cards.
                    if (auto* service = session.plugin->getController()->getLoginService()) {
                        view->addSeparator();
                        auto* refresh = view->addAction("Refresh room list");
                        auto* status = view->addAction(service->directoryStatus());
                        status->setEnabled(false);
                        QObject::connect(view, &QMenu::aboutToShow, service, [service, refresh, status] {
                            refresh->setEnabled(!service->refreshingRooms());
                            status->setText(service->directoryStatus());
                        });
                        QObject::connect(refresh, &QAction::triggered, service, &login::LoginService::refreshRoomList);
                    }
                    meters->setEnabled(true);
                    meters->menuAction()->setEnabled(true);
                    for (auto* action : meters->actions())
                        if (!action->isSeparator()) action->setEnabled(true);
                    QObject::connect(meters, &QMenu::triggered, saveTimer, [&session, saveTimer](QAction*) {
                        auto& prefs = session.prefs;
                        prefs.pendingMeter = AudioSlider::isPaintingPeaksOnly() ? 1
                                           : AudioSlider::isPaintingRmsOnly() ? 2 : 0;
                        prefs.pendingMax = AudioSlider::isPaintintMaxPeakMarker();
                        prefs.meterDirty = true;
                        saveTimer->start(350);
                    });
                }
                if (auto* themes = bar->findChild<QMenu*>("menuTheme")) {
                    QWidget* window = preview.get();
                    // Keep the original menu and translation hook. The legacy
                    // changeTheme handler sets the application-wide stylesheet.
                    QObject::disconnect(themes, SIGNAL(triggered(QAction*)), window, nullptr);
                    // Reuse MainWindow's disk-backed menu, including its folder shortcut.
                    auto* group = new QActionGroup(themes);
                    const auto root = Configurator::getInstance()->getThemesDir().absolutePath();
                    for (auto* item : themes->actions()) {
                        item->setEnabled(true);
                        if (!item->data().isValid()) continue;
                        item->setCheckable(true);
                        group->addAction(item);
                    }
                    themes->setEnabled(true);
                    themes->menuAction()->setEnabled(true);
                    auto applyTheme = [window, group, root](const QString& name) {
                        for (auto* item : group->actions()) {
                            if (item->data().toString() != name) continue;
                            const auto css = theme::Loader::loadCSS(root, name, false);
                            if (css.isEmpty()) return false;
                            // Map the standalone dialog type to the embedded Preferences form.
                            QString scoped = css;
                            // Host inputs live below the track view. Reuse its panel and button
                            // styles while retaining the combo box for keyboard and bus selection.
                            scoped.replace(QStringLiteral("LocalTrackView #inputPanel"),
                                           QStringLiteral("LocalTrackView #inputPanel, #stripInputPanel"));
                            scoped.replace(QStringLiteral("LocalTrackView #inputSelectionButton"),
                                           QStringLiteral("LocalTrackView #inputSelectionButton, #stripRoute"));
                            scoped += QStringLiteral(
                                "\n#stripRoute { background: transparent url(:/images/arrow-down.png) no-repeat center right; border: none; font-size: 9px; padding: 2px 16px 2px 2px; }"
                                "#stripRoute::drop-down { width: 0px; border: none; background: transparent; }"
                                "#stripRoute::down-arrow { image: none; width: 0px; height: 0px; }\n");
                            // Match the standalone selectors without overriding the theme's button states.
                            scoped.replace(QStringLiteral("NinjamTrackView"),QStringLiteral("QFrame#roomStrip"));
                            scoped.replace(QStringLiteral("MetronomePanel"),QStringLiteral("QWidget[objectName=\"roomMetronome\"]"));
                            scoped.replace(QStringLiteral("PreferencesDialog"), QStringLiteral("QDialog#vst3Preferences"));
                            if (name == QStringLiteral("Black_nm"))
                                scoped += QStringLiteral("\nQDialog#vst3Preferences QLabel { color: rgb(230,230,230); }");
                            if (name == QStringLiteral("Black_nm") || name == QStringLiteral("Navy_nm"))
                                scoped += QStringLiteral("\nQDialog#vst3Preferences QComboBox, QDialog#vst3Preferences QComboBox QAbstractItemView { background-color: #383838; color: #eeeeee; selection-background-color: #42648b; selection-color: white; }");
                            // Listen has two URL fields that need paired foreground and background colors.
                            const auto c = listenColors(name);
                            scoped += QStringLiteral(
                                "\nQDialog#PrivateServerWindow { background: %1; color: %3; border-image: none; }"
                                "QDialog#PrivateServerWindow QGroupBox { background: %1; color: %3;"
                                " border: 1px solid %4; margin-top: 0.8em; padding-top: 0.6em; }"
                                "QDialog#PrivateServerWindow QGroupBox::title { subcontrol-origin: margin;"
                                " subcontrol-position: top left; left: 6px; padding: 0 3px; background: %1; color: %3; }"
                                "QDialog#PrivateServerWindow QLabel { background: transparent; color: %3; }"
                                "QDialog#PrivateServerWindow QTextBrowser, QDialog#PrivateServerWindow QListWidget,"
                                "QDialog#PrivateServerWindow QPushButton { background: %2; color: %3; border-image: none;"
                                " border: 1px solid %4; selection-background-color: %5; selection-color: white; padding: 3px; }"
                                "QDialog#PrivateServerWindow QPushButton:enabled:hover,"
                                "QDialog#PrivateServerWindow QPushButton:pressed { background: %5; color: white; }"
                                "QDialog#PrivateServerWindow QPushButton:disabled { background: %1; color: %4; }")
                                .arg(c.panel, c.field, c.ink, c.edge, c.accent);
                            scoped += QStringLiteral(
                                "\nQDialog#vst3Preferences QWidget#tabInterface,"
                                "QDialog#vst3Preferences QWidget#tabRecording,"
                                "QDialog#vst3Preferences QWidget#tabVst3Metronome,"
                                "QDialog#vst3Preferences QWidget#tabListen { background: %1; border-image: none; }"
                                "QDialog#vst3Preferences #tabRecording QCheckBox,"
                                "QDialog#vst3Preferences #tabInterface QCheckBox,"
                                "QDialog#vst3Preferences #tabInterface QLabel,"
                                "QDialog#vst3Preferences #tabRecording QLabel,"
                                "QDialog#vst3Preferences #tabVst3Metronome QLabel,"
                                "QDialog#vst3Preferences #tabListen QLabel { background: transparent; color: %3; }"
                                "QDialog#vst3Preferences #tabVst3Metronome QComboBox,"
                                "QDialog#vst3Preferences #tabVst3Metronome QComboBox QAbstractItemView,"
                                "QDialog#vst3Preferences #tabVst3Metronome QSpinBox,"
                                "QDialog#vst3Preferences #tabRecording QLineEdit,"
                                "QDialog#vst3Preferences #tabListen QLineEdit,"
                                "QDialog#vst3Preferences #tabListen QComboBox,"
                                "QDialog#vst3Preferences #tabListen QComboBox QAbstractItemView,"
                                "QDialog#vst3Preferences #tabRecording QPushButton,"
                                "QDialog#vst3Preferences #tabInterface QPushButton,"
                                "QDialog#vst3Preferences #tabListen QPushButton {"
                                " background: %2; border-image: none; color: %3; border: 1px solid %4;"
                                " selection-background-color: %5; selection-color: white; padding: 3px; }"
                                "QDialog#vst3Preferences #tabVst3Metronome QSpinBox QLineEdit { background: %2; color: %3; border: none; padding: 0; }"
                                "QDialog#vst3Preferences #tabVst3Metronome QSpinBox:focus,"
                                "QDialog#vst3Preferences #tabListen QLineEdit:focus { border-color: %3; }"
                                "QDialog#vst3Preferences #tabListen QPushButton:hover,"
                                "QDialog#vst3Preferences #tabListen QPushButton:pressed { background: %5; color: white; }")
                                .arg(c.panel, c.field, c.ink, c.edge, c.accent);
                            scoped += QStringLiteral(
                                "\n#roomSettingsDialog, #roomFooter, #vst3RoomSidebar, #vst3RoomPage, #vst3RoomPage #roomTracks { background: %1; color: %3; }"
                                "#roomFooter QLabel, #roomFooter IntervalProgressDisplay, #vst3RoomSidebar QLabel, #vst3RoomPage QLabel, #vst3RoomPage IntervalProgressDisplay { color: %3; background: transparent; }"
                                "#roomFooter QComboBox, #roomFooter QSpinBox, #vst3RoomSidebar QTextBrowser, #vst3RoomSidebar QPlainTextEdit, #vst3RoomSidebar QLineEdit, #vst3RoomSidebar QPushButton, #vst3RoomPage QComboBox, #vst3RoomPage QSpinBox, #vst3RoomPage QTextBrowser, #vst3RoomPage QPlainTextEdit, #vst3RoomPage QLineEdit,"
                                "#vst3RoomPage > QPushButton { background: %2; color: %3; border: 1px solid %4; padding: 2px; }"
                                "#roomMetronome #labelMetronome { border:none; background:transparent; padding:0px; }"
                                "#roomMetronome #labelMetronome:checked { color:%3; font-weight:bold; }"
                                "#vst3RoomPage #roomGroup { background:%2; border:1px solid %4; }"
                                "#vst3RoomPage #roomStrip { background:%1; border:none; }"
                                "#vst3RoomPage > QPushButton:checked { background: %5; color: white; border: 2px solid %4; }"
                                "#roomFooter QProgressBar::chunk, #vst3RoomPage QProgressBar::chunk { background: #24bc8e; }")
                                .arg(c.panel,c.field,c.ink,c.edge,c.accent);
                            MapWidget::setNightMode(name.endsWith("_nm"));
                            window->setStyleSheet(scoped + QStringLiteral("#vst3RoomPage QLabel#musicianHeader { color:#101b2a; }\n")
                                                  + theme::Loader::loadEdits(root, name));
                            // The preview strip is outside localGroupChannels, so the
                            // normal updateLocalInputChannelsGeometry() exits early.
                            auto* panel = window->findChild<QWidget*>("leftPanel");
                            auto* tracks = window->findChild<QWidget*>("localTracksWidget");
                            if (panel && tracks) {
                                tracks->ensurePolished();
                                panel->setFixedWidth(tracks->sizeHint().width() + 12);
                            }
                            for (auto* meter : window->findChildren<AudioSlider*>())
                                meter->updateStyleSheet();
                            for (auto* map : window->findChildren<MapWidget*>()) map->update();
                            item->setChecked(true);
                            return true;
                        }
                        return false;
                    };
                    if (!applyTheme(session.prefs.loadTheme())) applyTheme(QStringLiteral("Navy_nm"));
                    QObject::connect(group, &QActionGroup::triggered, saveTimer,
                                     [applyTheme, saveTimer, &session](QAction* item) {
                        const auto name = item->data().toString();
                        if (!applyTheme(name)) return;
                        session.prefs.pendingTheme = name;
                        saveTimer->start(350);
                    });
                }
            }
            auto* timer = new QTimer(slider); 
            if(auto* group=preview->findChild<QWidget*>("secondInputStrip")){
                auto* f=&session.secondFader;
                const auto stored=browserState.value("vst3SecondStrip").toObject();
                auto save=[&session,layoutTimer](QString key,int value){
                    auto settings=layoutTimer->property("secondStrip").toMap();
                    settings.insert(key,value);
                    layoutTimer->setProperty("secondStrip",settings);
                    session.prefs.pendingLayout.insert("vst3SecondStrip",QJsonObject::fromVariantMap(settings));
                    layoutTimer->start(350);
                };
                layoutTimer->setProperty("secondStrip",stored.toVariantMap());
                auto* dual=preview->findChild<QAction*>("secondInputState");
                session.dualInput=dual && dual->isChecked();
                if(dual)QObject::connect(dual,&QAction::toggled,group,[&session](bool on){session.dualInput=on;});
                if(auto* level=group->findChild<AudioSlider*>("levelSlider")){
                    level->setPreviewMeter(true);level->setStereo(true);
                    level->setValue(stored.value("level").toInt(100));
                    f->position=level->value();
                    QObject::connect(level,&QSlider::valueChanged,level,[f,save](int v){f->position=v;save("level",v);});
                    QObject::connect(meterTimer,&QTimer::timeout,level,[&session,level]{session.secondMeter.refresh(level);});
                    QObject::connect(timer,&QTimer::timeout,level,&AudioSlider::flushPreviewToolTip);
                }
                if(auto* pan=group->findChild<PanSlider*>("panSlider")){
                    pan->setValue(stored.value("pan").toInt(0));f->pan=pan->value();
                    QObject::connect(pan,&QSlider::valueChanged,pan,[f,save](int v){f->pan=v;save("pan",v);});
                }
                if(auto* boost=group->findChild<BoostSpinBox*>("boostSpinBox")){
                    boost->setEnabled(true);
                    for(auto* arrow:boost->findChildren<QToolButton*>())arrow->setEnabled(true);
                    const int db=BoostSpinBox::normalizedDb(stored.value("boost").toInt());
                    boost->setBoostDb(db);
                    f->boostDb=db;
                    QObject::connect(boost,&BoostSpinBox::boostChanged,boost,[f,save](int v){f->boostDb=v;save("boost",v);});
                }
                if(auto* icon=group->findChild<InstrumentsButton*>("instrumentsButton")){
                    for(QWidget* w=icon;w && w!=group;w=w->parentWidget())w->setEnabled(true);
                    for(auto* w:icon->findChildren<QWidget*>())w->setEnabled(true);
                    {
                        const QSignalBlocker blocked(icon);
                        const auto saved=static_cast<InstrumentIndex>(stored.value("icon").toInt(int(InstrumentIndex::JamTabaIcon)));
                        icon->setInstrumentIcon(quint8(instrumentIndexToString(saved)==icon->property("channelName").toString()
                            ? saved : InstrumentIndex::JamTabaIcon));
                    }
                    QObject::connect(icon,&InstrumentsButton::iconChanged,icon,[save](quint8 v){save("icon",v);});
                }
                auto wire=[group,save,stored](const char* name,QString key,std::atomic<bool>* value){
                    if(auto* b=group->findChild<QPushButton*>(name)){
                        b->setEnabled(true);
                        b->setChecked(!key.isEmpty() && stored.value(key).toInt()!=0);
                        value->store(b->isChecked());
                        QObject::connect(b,&QPushButton::toggled,b,[save,key,value](bool v){value->store(v);if(!key.isEmpty())save(key,v);});
                    }
                };
                wire("buttonStereoInversion","swap",&f->swapped);
                wire("muteButton","mute",&f->muted);
                wire("soloButton",QString(),&f->soloed);
                if(dual)QObject::connect(dual,&QAction::toggled,group,[group](bool on){
                    if(!on)if(auto* s=group->findChild<QPushButton*>("soloButton"))s->setChecked(false);
                });
            }
            if (auto* pan = preview->findChild<PanSlider*>("panSlider")) {
                pan->enablePreviewToolTipThrottle();
                QObject::connect(timer, &QTimer::timeout, pan, &PanSlider::flushPreviewToolTip);
                pan->setFocusPolicy(Qt::NoFocus);
                {
                    const QSignalBlocker blocked(pan);
                    pan->setValue(fader->pan.load());
                    QMetaObject::invokeMethod(pan, "updateToolTipValue", Qt::DirectConnection);
                }
                QObject::connect(pan, &QSlider::valueChanged, pan, [fader, saveTimer, &session](int v) {
                    fader->pan.store(v);
                    session.prefs.pendingPan = v;
                    session.prefs.panDirty = true;
                    saveTimer->start(350);
                });
            }
            if (auto* boost = preview->findChild<BoostSpinBox*>("boostSpinBox")) {
                boost->setEnabled(true);
                for (auto* arrow : boost->findChildren<QToolButton*>()) {
                    arrow->setFocusPolicy(Qt::NoFocus);
                    arrow->setEnabled(true);
                }
                const int db = fader->boostDb.load();
                boost->setBoostDb(db);
                QObject::connect(boost, &BoostSpinBox::boostChanged, boost, [fader, saveTimer, &session](int value) {
                    fader->boostDb.store(value);
                    session.prefs.pendingBoost = value;
                    session.prefs.boostDirty = true;
                    saveTimer->start(350);
                });
            }
            if (auto* instrument = preview->findChild<InstrumentsButton*>("instrumentsButton")) {
                instrument->setFocusPolicy(Qt::NoFocus);
                if (instrument->toolTip().isEmpty()) instrument->setToolTip(QStringLiteral("Select instrument"));
                for (auto* w = static_cast<QWidget*>(instrument); w && !w->isEnabled() && w->objectName() != "leftPanel" && !w->isWindow(); w = w->parentWidget())
                    w->setEnabled(true);
                if (auto* menu = instrument->findChild<QWidget*>("instrumentsMenu")) {
                    menu->setEnabled(true);
                    for (auto* choice : menu->findChildren<QToolButton*>()) {
                        choice->setFocusPolicy(Qt::NoFocus);
                        choice->setEnabled(true);
                    }
                }
                const int saved = session.prefs.loadInstrument();
                {
                    const QSignalBlocker blocked(instrument);
                    const auto index=static_cast<InstrumentIndex>(saved);
                    instrument->setInstrumentIcon(quint8(instrumentIndexToString(index)==instrument->property("channelName").toString()
                        ? index : InstrumentIndex::JamTabaIcon));
                }
                QObject::connect(instrument, &InstrumentsButton::iconChanged, saveTimer,
                    [&session, saveTimer](quint8 index) {
                        session.prefs.pendingInstrument = index;
                        saveTimer->start(350);
                    });
            }
            if (auto* swapButton = preview->findChild<QPushButton*>("buttonStereoInversion")) {
                swapButton->setFocusPolicy(Qt::NoFocus);
                swapButton->setToolTip("Invert stereo (swap left and right before pan)");
                swapButton->setChecked(fader->swapped.load());
                swapButton->setEnabled(true);
                QObject::connect(swapButton, &QPushButton::toggled, swapButton, [fader, saveTimer, &session](bool on) {
                    fader->swapped.store(on);
                    session.prefs.pendingSwap = on;
                    session.prefs.swapDirty = true;
                    saveTimer->start(350);
                });
            }
            if (auto* mute = preview->findChild<QPushButton*>("muteButton")) {
                mute->setFocusPolicy(Qt::NoFocus);
                if (mute->toolTip().isEmpty()) mute->setToolTip(QStringLiteral("Mute"));
                mute->setChecked(fader->muted.load());
                QObject::connect(mute, &QPushButton::toggled, mute, [fader, saveTimer, &session](bool on) {
                    fader->muted.store(on);
                    session.prefs.pendingMute = on;
                    session.prefs.muteDirty = true;
                    saveTimer->start(350);
                });
            }
            if (auto* solo = preview->findChild<QPushButton*>("soloButton")) {
                solo->setFocusPolicy(Qt::NoFocus);
                if (solo->toolTip().isEmpty()) solo->setToolTip(QStringLiteral("Solo"));
                solo->setChecked(fader->soloed.load());
                QObject::connect(solo, &QPushButton::toggled, solo, [fader](bool on) {
                    fader->soloed.store(on);
                });
            }
            QObject::connect(saveTimer, &QTimer::timeout, slider, [&session] { session.prefs.flush(); });
            QObject::connect(slider, &QSlider::valueChanged, slider, [position, saveTimer, &session](int v) {
                session.editor->sharedLevel.store(true);
                position->store(v);
                session.prefs.pending = v;
                session.prefs.dirty = true;
                saveTimer->start(350);
            });
            QPointer<AudioSlider> master = preview->findChild<AudioSlider*>("masterFader");
            if (master) {
                if (auto* bottom = preview->findChild<QWidget*>("bottomPanel"))
                    bottom->setEnabled(true);
                master->setEnabled(true);
                master->setFocusPolicy(Qt::NoFocus);
                master->setPreviewMeter(true);
                master->setSliderOnly(false);
                master->setShowMeterOnly(false);
                master->setStereo(true);
                {
                    const QSignalBlocker blocked(master.data());
                    master->setValue(session.editor->master.position.load());
                    QMetaObject::invokeMethod(master.data(), "updateToolTipValue", Qt::DirectConnection);
                }
                QObject::connect(master.data(), &QSlider::valueChanged, saveTimer, [&session, saveTimer](int v) {
                    session.editor->master.position.store(v);
                    session.prefs.pendingMaster = v;
                    session.prefs.masterDirty = true;
                    saveTimer->start(350);
                });
            }
            QObject::connect(timer, &QTimer::timeout, slider, [&session, slider, position, sync, master] {
                if (slider->value() != position->load()) sync();
                slider->flushPreviewToolTip();
                if (master) master->flushPreviewToolTip();
            });
            QObject::connect(meterTimer, &QTimer::timeout, slider, [&session, slider, master] {
                session.meter.refresh(slider);
                if (master) session.outputMeter.refresh(master.data());
            });
            // The VST3 editor does not run the standalone window timer.
            QObject::connect(meterTimer, &QTimer::timeout, preview.get(), &MainWindow::refreshRoomStreamPlot);
            meterTimer->start();
            timer->start(33);
            trace32("input meter attached");
        }
        if (auto tabs = preview->findChild<QTabWidget*>("contentTabWidget"))
            new RoomLayoutTrace(tabs);
        if (auto field = preview->findChild<QLineEdit*>("userNameLineEdit")) {
            // Share the local name across projects in this Windows profile.
            QJsonObject profile;
            if (session.editor->hasUsername) field->setText(session.editor->username);
            else if (session.prefs.readRoot(profile) && profile.value("userName").isString()) {
                const QString saved = profile.value("userName").toString();
                if (QRegularExpression("^[a-zA-Z0-9_-]{0,16}\\z").match(saved).hasMatch())
                    field->setText(saved);
            }
            auto* nameTimer = new QTimer(field);
            nameTimer->setSingleShot(true);
            QObject::connect(nameTimer, &QTimer::timeout, field, [&session] { session.prefs.flush(); });
            QObject::connect(field, &QLineEdit::textEdited, field, [&session, nameTimer](QString name) {
                session.prefs.pendingName = name.replace(" ", "_");
                session.prefs.nameDirty = true;
                nameTimer->start(350);
            });
            new UsernameEvents(field);
        }
#if defined(_WIN32) || defined(__linux__)
        preview->setWindowFlags(Qt::FramelessWindowHint);
        preview->setAttribute(Qt::WA_NativeWindow);
#ifdef __linux__
        // Create the QWidget backing store before changing the window hierarchy.
        preview->setAttribute(Qt::WA_DontShowOnScreen);
        preview->show();
        preview->hide();
        preview->setAttribute(Qt::WA_DontShowOnScreen, false);
#endif
#else
        session.container.reset(createMacView());
        preview->setParent(session.container.get(), Qt::Widget);
        session.container->setAttribute(Qt::WA_NativeWindow);
#endif
    }
    trace32("resize preview");
    preview->resize(width,height);
    trace32("native handle");
#ifdef _WIN32
    HostView hwnd = reinterpret_cast<HostView>(preview->winId());
    SetLastError(0);
    if (!SetParent(hwnd,parent) && GetLastError()!=0) return false;
    SetWindowLongPtrW(hwnd,GWL_STYLE,(GetWindowLongPtrW(hwnd,GWL_STYLE)&~WS_POPUP)|WS_CHILD);
#elif defined(__linux__)
    // Qt wraps the DAW's XID without taking ownership of the host window.
    if (!preview->winId()) return false;
    session.hostWindow.reset(QWindow::fromWinId(reinterpret_cast<WId>(parent)));
    if (!session.hostWindow || !preview->windowHandle()) return false;
    preview->windowHandle()->setParent(session.hostWindow.get());
    preview->move(0, 0);
#else
    session.container->resize(width,height);
    attachMacView(session.container.get(),parent,width,height);
    session.container->show();
#endif
    trace32("show preview");
    preview->show();
    preview->setVstCameraPreviewEnabled(true);
#ifdef _WIN32
    SetWindowPos(hwnd,nullptr,0,0,width,height,SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
#endif
    const int count = preview->restoreCachedPublicRooms();
    trace32("cached public rooms", count);
    if (!count && !session.editor->rooms.isEmpty())
        preview->restorePreviewRooms(session.editor->rooms);
    // Project restoration can block the host event loop well beyond the HTTP timeout.
    if (auto* directory = session.plugin->getController()->getLoginService())
        QTimer::singleShot(0, directory, [directory] { directory->startRoomDirectory(); });
    trace32("preview attached");
    return true;
}

extern "C" void* createOriginalWindowPreview(HostView parent, int width, int height) {
    if (!activeSession || !activeSession->editor->attached.expired() ||
        !attachPreview(*activeSession, parent, width, height))
        return nullptr;
    auto* handle = new EditorHandle(std::make_shared<EditorAttachment>(parent, width, height));
    activeSession->editor->attached = *handle;
    return handle;
}

extern "C" void resizeOriginalWindowPreview(void* p, int width, int height) {
    if (!p || !qApp || QThread::currentThread() != qApp->thread()) return;
    const auto handle = *static_cast<EditorHandle*>(p);
    // The view survives temporary processor teardown during transport changes.
    handle->width = width;
    handle->height = height;
    if (!activeSession || activeSession->editor->attached.lock() != handle ||
        !activeSession->preview || !validHostView(handle->parent)) return;
    auto* preview = activeSession->preview.get();
#ifdef _WIN32
    HostView hwnd = reinterpret_cast<HostView>(preview->winId());
    if (GetParent(hwnd) == handle->parent)
        SetWindowPos(hwnd, nullptr, 0, 0, width, height, SWP_NOZORDER | SWP_NOACTIVATE);
#elif defined(__linux__)
    preview->resize(width, height);
#else
    if (activeSession->container) {
        activeSession->container->resize(width,height);
        preview->resize(width,height);
    }
#endif
}

// VST3 asks for the view rectangle before the native child is attached.
extern "C" void originalEditorSize(int* width, int* height) {
    const QSize saved = Vst3Profile::editorSize(Vst3Profile::iniPath());
#ifdef _WIN32
    RECT work = {};
    if (!SystemParametersInfoW(SPI_GETWORKAREA, 0, &work, 0)) return;
    if (saved.width() >= 990 && saved.width() <= work.right - work.left)
        *width = saved.width();
    if (saved.height() >= 600 && saved.height() <= work.bottom - work.top)
        *height = saved.height();
#else
    if (!qApp || !QGuiApplication::primaryScreen()) return;
    const auto area = QGuiApplication::primaryScreen()->availableSize();
    if (saved.width() >= 990 && saved.width() <= area.width()) *width = saved.width();
    if (saved.height() >= 600 && saved.height() <= area.height()) *height = saved.height();
#endif
}

extern "C" void hideOriginalWindowPreview(void* p) {
    std::unique_ptr<EditorHandle> handle(static_cast<EditorHandle*>(p));
    if (!handle || !*handle || !activeSession || activeSession->editor->attached.lock() != *handle)
        return;
    activeSession->prefs.pendingSize = QSize((*handle)->width, (*handle)->height);
    activeSession->prefs.flush();
    finishUsernameEdit(p);
    activeSession->editor->attached.reset();
    if (!activeSession->preview) return;
    auto* preview = activeSession->preview.get();
    trace32("hide preview");
    // A hidden plugin editor must not leave a chat session running.
    if (auto* page = preview->findChild<QWidget*>("vst3RoomPage"))
        if (auto* leave = page->findChild<QPushButton*>("vst3LeaveRoom")) leave->click();
    if (auto* dialog = preview->findChild<QDialog*>("vst3Preferences"))
        dialog->reject();
    if (auto* info = preview->findChild<QDialog*>("vst3VersionInfo"))
        info->reject();
    preview->setVstCameraPreviewEnabled(false);
    preview->hide();
#ifdef _WIN32
    SetParent(reinterpret_cast<HostView>(preview->winId()),nullptr);
#elif defined(__linux__)
    if (preview->windowHandle()) preview->windowHandle()->setParent(nullptr);
    // The DAW may destroy its XID from a different X connection as soon
    // as removed() returns. Finish the reparent request before that happens.
    QGuiApplication::sync();
    activeSession->hostWindow.reset();
#else
    if (activeSession->container) {
        activeSession->container->hide();
        detachMacView(activeSession->container.get());
    }
#endif
}
