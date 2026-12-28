#pragma once
#include "audio/core/PluginDescriptor.h"
#include <QApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageBox>
#include <QProcess>
#include <QProgressDialog>
#include <QSettings>
#include <QSet>
#include <functional>

namespace vst3 {
inline bool excluded(const QString& path,const QStringList& blacklist)
{
    for (const auto& entry:blacklist) {
        if (entry.isEmpty()) continue;
        const auto normalized=QDir::fromNativeSeparators(entry);
        if (!path.compare(normalized,Qt::CaseInsensitive) ||
            normalized.startsWith(path+"/",Qt::CaseInsensitive)) return true;
    }
    return false;
}

inline QList<audio::PluginDescriptor> catalog(const QByteArray& records,const QStringList& blacklist)
{
    QList<audio::PluginDescriptor> list;
    QSet<QString> seen;
    for (const auto& line:records.split('\n')) {
        if (!line.startsWith("JT-VST3 ")) continue;
        const auto report=QJsonDocument::fromJson(line.mid(8)).object();
        const auto path=report["module"].toString();
        if (!QDir::isAbsolutePath(path) || !path.endsWith(".vst3",Qt::CaseInsensitive) ||
            !QFileInfo::exists(path) || excluded(path,blacklist)) continue;
        for (const auto& value:report["classes"].toArray()) {
            const auto item=value.toObject();
            const auto id=item["classId"].toString().toLatin1();
            const QString name=item["name"].toString().trimmed();
            if (name.isEmpty() || id.size()!=32 || QByteArray::fromHex(id).toHex()!=id) continue;
            const auto key=QString::fromLatin1(id)+":"+path;
            if (seen.contains(key)) continue;
            seen.insert(key);
            list.append(audio::PluginDescriptor(name,audio::PluginDescriptor::VST3_Plugin,
                                                item["vendor"].toString(),key));
        }
    }
    return list;
}

inline QByteArray savedCatalog()
{
    return QSettings("Jamtaba Classic","VST3").value("effects").toByteArray();
}

inline bool hasCompletedScan()
{
    // The scanner emits this marker even when no instruments or effects are installed.
    return savedCatalog().contains("JT-VST3-DONE");
}

inline void scan(QWidget* parent,const QStringList& folders,const QStringList& blacklist,
                 std::function<void()> continueScan, std::function<void()> interrupted = {})
{
    auto* progress=new QProgressDialog(QObject::tr("Scanning VST3 plugins…"),QObject::tr("Cancel"),0,0,parent);
    progress->setWindowModality(Qt::ApplicationModal);
    progress->setMinimumDuration(0);
    auto* scanner=new QProcess(progress);
    auto env=QProcessEnvironment::systemEnvironment();
    env.insert("JT_VST3_SKIP",QString::fromUtf8(QJsonDocument(QJsonArray::fromStringList(blacklist)).toJson(QJsonDocument::Compact)));
    scanner->setProcessEnvironment(env);
    QObject::connect(progress,&QProgressDialog::canceled,scanner,&QProcess::kill);
    QObject::connect(scanner,&QProcess::errorOccurred,progress,[progress,interrupted](QProcess::ProcessError e){
        if (e!=QProcess::FailedToStart) return;
        progress->deleteLater();
        QMessageBox::warning(progress->parentWidget(),"VST3",QObject::tr("Could not start VstScanner."));
        if (interrupted) interrupted();
    });
    QObject::connect(scanner,QOverload<int,QProcess::ExitStatus>::of(&QProcess::finished),progress,
        [progress,scanner,continueScan,interrupted](int code,QProcess::ExitStatus status){
            const bool canceled=progress->wasCanceled();
            progress->hide();
            progress->deleteLater();
            if (canceled) {
                if (interrupted) interrupted();
                return;
            }
            const auto data=scanner->readAllStandardOutput();
            if (code || status!=QProcess::NormalExit || !data.contains("JT-VST3-DONE")) {
                QMessageBox::warning(progress->parentWidget(),"VST3",QObject::tr("Scan failed. Previous plugins were kept."));
            } else {
                QSettings("Jamtaba Classic","VST3").setValue("effects",data);
            }
            continueScan();
        });
    QStringList args{"--vst3-list","--defaults"};
    for (const auto& dir:folders) if (!dir.isEmpty() && QDir(dir).exists()) args.append(dir);
    auto executable=QCoreApplication::applicationDirPath()+"/VstScanner";
#ifdef Q_OS_WIN
    executable+=".exe";
#endif
    scanner->start(executable,args);
    progress->show();
}
}
