#pragma once
#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <dlfcn.h>

// A DAW owns the main bundle. Resolve Qt's plug-ins relative to this module.
static void prepareMacQtHost()
{
    if (!QCoreApplication::instance()) {
        QCoreApplication::setAttribute(Qt::AA_PluginApplication);
        QCoreApplication::setAttribute(Qt::AA_DontUseNativeMenuBar);
    }
    Dl_info image{};
    if (dladdr(reinterpret_cast<const void*>(&prepareMacQtHost), &image) && image.dli_fname) {
        const auto plugins = QFileInfo(QString::fromUtf8(image.dli_fname)).dir().absoluteFilePath("../PlugIns");
        if (QDir(plugins).exists()) QCoreApplication::addLibraryPath(QDir(plugins).canonicalPath());
    }
}
