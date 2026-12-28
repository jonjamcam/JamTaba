#pragma once

#include <QFile>
#include <QFileInfo>
#include <QLibrary>
#include "pluginterfaces/base/ipluginbase.h"
#if defined(Q_OS_MAC)
#include <CoreFoundation/CoreFoundation.h>
#elif defined(Q_OS_LINUX)
#include <dlfcn.h>
#endif

// Use the same binary and module lifetime rules in discovery and playback.
namespace jtmodule {
#ifdef Q_OS_MAC
inline CFBundleRef createBundle(const QString& path)
{
    const auto bytes=QFile::encodeName(path);
    auto url=CFURLCreateFromFileSystemRepresentation(nullptr,
        reinterpret_cast<const UInt8*>(bytes.constData()),bytes.size(),true);
    if (!url) return nullptr;
    auto bundle=CFBundleCreate(nullptr,url);
    CFRelease(url);
    return bundle;
}
#endif

inline QString binary(const QFileInfo& module)
{
    if (!module.isAbsolute() || module.suffix().compare("vst3",Qt::CaseInsensitive)
        || module.isSymLink() || module.completeBaseName().startsWith("JamTaba",Qt::CaseInsensitive))
        return {};
    if (module.isFile()) return module.absoluteFilePath();
    const auto root=module.canonicalFilePath();
    if (root.isEmpty()) return {};
#ifdef Q_OS_MAC
    // CFBundleExecutable may differ from the displayed bundle name.
    auto bundle=createBundle(root);
    if (!bundle) return {};
    auto url=CFBundleCopyExecutableURL(bundle);
    CFRelease(bundle);
    if (!url) return {};
    auto path=CFURLCopyFileSystemPath(url,kCFURLPOSIXPathStyle);
    CFRelease(url);
    if (!path) return {};
    const QFileInfo file(QString::fromCFString(path));
    CFRelease(path);
#elif defined(Q_OS_LINUX)
    const QFileInfo file(root+"/Contents/x86_64-linux/"+module.completeBaseName()+".so");
#else
    const QFileInfo file(root+"/Contents/x86_64-win/"+module.fileName());
#endif
    if (!file.isFile() || file.isSymLink() || !file.canonicalFilePath().startsWith(root+"/")) return {};
    return file.absoluteFilePath();
}

class Library {
    Q_DISABLE_COPY(Library)
    using Exit=bool (PLUGIN_API*)();
    Exit close=nullptr;
#ifdef Q_OS_LINUX
    void* handle=nullptr;
#else
    QLibrary library;
#ifdef Q_OS_MAC
    CFBundleRef bundle=nullptr;
#endif
#endif
public:
    Library()=default;
    ~Library() {
        if (close) close();
#ifdef Q_OS_LINUX
        if (handle) dlclose(handle);
#elif defined(Q_OS_MAC)
        library.unload();
        if (bundle) CFRelease(bundle);
#endif
    }
    GetFactoryProc open(const QString& path,const QString& file) {
        Q_UNUSED(path);
#ifdef Q_OS_LINUX
        handle=dlopen(QFile::encodeName(file).constData(),RTLD_NOW|RTLD_LOCAL);
        if (!handle) return nullptr;
        auto resolve=[this](const char* key){return dlsym(handle,key);};
#else
        library.setFileName(file);
        if (!library.load()) return nullptr;
        auto resolve=[this](const char* key){return library.resolve(key);};
#endif
        const auto get=reinterpret_cast<GetFactoryProc>(resolve("GetPluginFactory"));
        if (!get) return nullptr;
#ifdef Q_OS_LINUX
        const auto init=reinterpret_cast<bool(*)(void*)>(resolve("ModuleEntry"));
        if (init && !init(handle)) return nullptr;
        close=reinterpret_cast<Exit>(resolve("ModuleExit"));
#elif defined(Q_OS_MAC)
        bundle=createBundle(path);
        const auto init=reinterpret_cast<bool(*)(CFBundleRef)>(resolve("bundleEntry"));
        if (!bundle || (init && !init(bundle))) return nullptr;
        close=reinterpret_cast<Exit>(resolve("bundleExit"));
#else
        const auto init=reinterpret_cast<Exit>(resolve("InitDll"));
        if (init && !init()) return nullptr;
        close=reinterpret_cast<Exit>(resolve("ExitDll"));
#endif
        return get;
    }
};
}
