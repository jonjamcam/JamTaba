#include "Vst3Scan.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include <QCoreApplication>
#include <QDirIterator>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLibrary>
#include <QProcess>
#include <QSet>
#include <cstdio>
#include <cstring>
#include <memory>
#ifdef Q_OS_WIN
#include <windows.h>
#include <objbase.h>
#endif

namespace vst3scan {
namespace {
using namespace Steinberg;

template<size_t N>
QString field(const char (&bytes)[N])
{
    const auto end = static_cast<const char*>(std::memchr(bytes, 0, N));
    return QString::fromUtf8(bytes, end ? int(end-bytes) : int(N)).trimmed();
}

// Factory metadata identifies candidates only. Bus layouts must still be
// negotiated when the component is instantiated.
QJsonArray effects(IPluginFactory2& factory)
{
    QJsonArray result;
    PFactoryInfo vendor{};
    const QString maker = factory.getFactoryInfo(&vendor)==kResultOk ? field(vendor.vendor) : QString();
    QSet<QByteArray> seen;
    const int count = factory.countClasses();
    if (count < 0 || count > 4096) return result;
    for (int i=0; i<count; ++i) {
        PClassInfo2 info{};
        if (factory.getClassInfo2(i,&info)!=kResultOk || field(info.category)!=kVstAudioEffectClass)
            continue;
        const auto tags=field(info.subCategories).split('|');
        if (!tags.contains("Fx") || tags.contains("Instrument") || tags.contains("Synth")
            || tags.contains("Generator") || tags.contains("OnlyOfflineProcess")) continue;
        const QByteArray id(info.cid,sizeof(info.cid));
        const auto name=field(info.name);
        if (id==QByteArray(16,0) || seen.contains(id) || name.isEmpty()
            || name.startsWith("JamTaba",Qt::CaseInsensitive)) continue;
        seen.insert(id);
        // Exact factory bytes for createInstance, not a display UUID.
        result.append(QJsonObject{{"classId",QString::fromLatin1(id.toHex())},
            {"name",name},{"vendor",field(info.vendor).isEmpty()?maker:field(info.vendor)}});
    }
    return result;
}

QString binary(const QFileInfo& module)
{
    if (module.suffix().compare("vst3",Qt::CaseInsensitive) || module.isSymLink()
        || module.completeBaseName().startsWith("JamTaba",Qt::CaseInsensitive)) return {};
    if (module.isFile()) return module.absoluteFilePath();
    const auto path=module.absoluteFilePath()+"/Contents/x86_64-win/"+module.fileName();
    const QFileInfo file(path);
    if (!file.isFile() || file.isSymLink() ||
        !file.canonicalFilePath().startsWith(module.canonicalFilePath()+"/",Qt::CaseInsensitive)) return {};
    return path;
}

template<class T> struct Release { void operator()(T* p) const { p->release(); } };
struct ModuleExit {
    using Function=bool (PLUGIN_API*)();
    Function close;
    ~ModuleExit() { if (close) close(); }
};

bool probe(const QString& path, QJsonArray& classes)
{
    const QString file=binary(QFileInfo(path));
    if (file.isEmpty()) return false;
    QLibrary library(file);
    if (!library.load()) return false;
    using Init=bool (PLUGIN_API*)();
    const auto get=reinterpret_cast<GetFactoryProc>(library.resolve("GetPluginFactory"));
    const auto init=reinterpret_cast<Init>(library.resolve("InitDll"));
    if (!get || (init && !init())) return false;
    ModuleExit exit{reinterpret_cast<ModuleExit::Function>(library.resolve("ExitDll"))};
    std::unique_ptr<IPluginFactory,Release<IPluginFactory>> factory(get());
    if (!factory) return false;
    void* ptr=nullptr;
    if (factory->queryInterface(INLINE_UID_OF(IPluginFactory2),&ptr)!=kResultOk || !ptr)
        return false;
    std::unique_ptr<IPluginFactory2,Release<IPluginFactory2>> details(static_cast<IPluginFactory2*>(ptr));
    classes=effects(*details);
    return true;
}

void output(const QJsonObject& object)
{
    const auto line=QJsonDocument(object).toJson(QJsonDocument::Compact);
    std::fprintf(stdout,"JT-VST3 %s\n",line.constData());
    std::fflush(stdout);
}

void scanOne(const QString& path)
{
    QProcess worker;
    worker.setStandardErrorFile(QProcess::nullDevice());
    worker.start(QCoreApplication::applicationFilePath(),QStringList{"--vst3-probe",path});
    QJsonObject report{{"module",path}};
    if (!worker.waitForStarted(3000)) report["error"]="start";
    else if (!worker.waitForFinished(15000)) {
        worker.kill();
        worker.waitForFinished(2000);
        report["error"]="timeout";
    } else if (worker.exitStatus()!=QProcess::NormalExit || worker.exitCode()!=0) {
        report["error"]="probe";
    } else {
        // Plug-ins can log to stdout. Accept only our final framed record.
        const auto bytes=worker.readAllStandardOutput().trimmed();
        const int offset=bytes.lastIndexOf("JT-VST3 ");
        const auto classes=QJsonDocument::fromJson(bytes.mid(offset+8)).object().value("classes");
        if (offset<0 || !classes.isArray()) report["error"]="invalid response";
        else report["classes"]=classes;
    }
    output(report);
}
}

int run(const QStringList& arguments)
{
    if (arguments.value(0)=="--vst3-probe") {
        if (arguments.size()!=2) return 2;
#ifdef Q_OS_WIN
        SetErrorMode(SEM_FAILCRITICALERRORS|SEM_NOGPFAULTERRORBOX|SEM_NOOPENFILEERRORBOX);
        const HRESULT com=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
        if (FAILED(com)) return 3;
#endif
        QJsonArray classes;
        const bool ok=probe(arguments[1],classes);
#ifdef Q_OS_WIN
        CoUninitialize();
#endif
        if (!ok) return 4;
        output({{"classes",classes}});
        return 0;
    }
    if (arguments.value(0)!="--vst3-list") return 2;
    QStringList roots=arguments.mid(1);
    const bool defaults=roots.removeAll("--defaults")>0;
    const auto skip=QJsonDocument::fromJson(qgetenv("JT_VST3_SKIP")).array();
    if (defaults || roots.isEmpty()) {
        for (auto key : {"CommonProgramFiles","LOCALAPPDATA"}) {
            const auto root=qEnvironmentVariable(key);
            if (!root.isEmpty())
                roots.append(root+(qstrcmp(key,"LOCALAPPDATA")==0?"/Programs/Common/VST3":"/VST3"));
        }
    }
    QSet<QString> seen;
    while (!roots.isEmpty()) {
        const QFileInfo item(roots.takeLast());
        const auto path=item.canonicalFilePath();
        if (path.isEmpty() || item.isSymLink() || seen.contains(path.toCaseFolded())) continue;
        seen.insert(path.toCaseFolded());
        if (!item.suffix().compare("vst3",Qt::CaseInsensitive)) {
            const auto file=binary(item);
            bool excluded=false;
            for (const auto& entry:skip) {
                const auto blocked=QDir::fromNativeSeparators(entry.toString());
                if (!blocked.compare(path,Qt::CaseInsensitive) || !blocked.compare(file,Qt::CaseInsensitive))
                    excluded=true;
            }
            if (!excluded && !file.isEmpty()) scanOne(path);
            continue; // A bundle is one module, never descend into its Contents.
        }
        if (!item.isDir()) continue;
        QDirIterator entries(path,QDir::Dirs|QDir::Files|QDir::NoDotAndDotDot|QDir::NoSymLinks);
        while (entries.hasNext()) {
            entries.next();
            if (entries.fileInfo().isDir() || entries.fileName().endsWith(".vst3",Qt::CaseInsensitive))
                roots.append(entries.filePath());
        }
    }
    std::puts("JT-VST3-DONE");
    return 0;
}
}
