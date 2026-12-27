#pragma once
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QFileInfo>
#include <QMessageBox>
#include <QActionGroup>
#include <QMenu>
#include <QToolButton>
#include <QVBoxLayout>
#include <QPointer>
#include <QProcess>
#include <QPushButton>
#include <QSettings>
#include <QTimer>
#include <QWidget>

namespace externalVideo {
inline QString executable()
{
    return QCoreApplication::applicationDirPath() + "/JamTabaVideo/JamTabaVideo.exe";
}

inline bool selected()
{
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, "JamTaba Revival", "ExternalVideo");
    return settings.value("enabled", QFileInfo::exists(executable())).toBool();
}

// This identifier is public routing information. Never include login credentials.
inline QByteArray stream(const QString &server, quint16 port, const QString &user)
{
    if (server.trimmed().isEmpty() || !port || user.trimmed().isEmpty()) return {};
    const auto material = QByteArray("jt02\n") + server.trimmed().toLower().toUtf8()
        + '\n' + QByteArray::number(port) + '\n' + user.trimmed().toUtf8();
    return QCryptographicHash::hash(material, QCryptographicHash::Sha256).toHex().left(32);
}

inline QWidget *surface(QWidget *parent)
{
    auto *tile = new QWidget(parent);
    tile->setObjectName("externalVideoSurface");
    tile->setFixedHeight(84);
    tile->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    tile->hide();
    return tile;
}

// All IPC runs on the GUI thread. The child owns every WebView and camera.
class Session final : public QObject {
    QPointer<QWidget> room;
    QPushButton *button;
    QString helper;
    bool receiveOnly;
    QAction *externalClient;
    QWidget *preview;
    QToolButton *options;
    QProcess process;
    QTimer timer;
    QByteArray last;
    QByteArray publisher;
    QString server;
    quint16 port = 0;
    bool stopping = false;

    void reset()
    {
        timer.stop();
        last.clear();
        stopping = false;
        if (room)
            for (auto *tile : room->findChildren<QWidget*>("externalVideoSurface")) tile->hide();
        preview->hide();
        options->setEnabled(true);
        button->setChecked(false);
        button->setAccessibleName(externalClient->isChecked() ? tr("External video client") : tr("VDO.Ninja camera"));
        if (externalClient->isChecked()) {
            button->setEnabled(false);
            button->setText(tr("External video"));
            button->setToolTip(tr("Desktop video is off. Start video separately on your other device. Pairing and sync are unavailable."));
            return;
        }
        button->setEnabled(room && !publisher.isEmpty());
        button->setText(receiveOnly ? tr("Receive") : tr("Camera"));
        button->setToolTip(receiveOnly ? tr("Receive VDO.Ninja video without opening a camera")
                                      : tr("Share camera with VDO.Ninja (public, live video)"));
    }

    void sendLayout()
    {
        if (!room) { stop(); return; }
        if (process.state() != QProcess::Running || process.bytesToWrite()) return;
        QByteArray line = publisher;
        if (!receiveOnly) {
            line += ' ';
            line += QByteArray::number(qulonglong(preview->winId()));
            line += ':';
            line += publisher;
        }
        int count = 0;
        for (auto *tile : room->findChildren<QWidget*>("externalVideoSurface")) {
            const auto peer = stream(server, port, tile->property("peer").toString());
            if (peer.isEmpty() || peer == publisher || !tile->property("vertical").toBool() || count >= 12) {
                tile->hide();
                continue;
            }
            tile->show();
            ++count;
            line += ' ';
            line += QByteArray::number(qulonglong(tile->winId()));
            line += ':';
            line += peer;
        }
        if (line == last) return;
        last = line;
        process.write(line + '\n');
    }

    void start()
    {
        if (externalClient->isChecked() || !room || publisher.isEmpty() || stopping) { reset(); return; }
        QSettings settings(QSettings::IniFormat, QSettings::UserScope, "JamTaba Revival", "ExternalVideo");
        if (!receiveOnly && !settings.value("publicWarningAccepted", false).toBool()) {
            const auto before = room;
            const auto answer = QMessageBox::question(button, tr("Public camera stream"),
                tr("Share live camera video via VDO.Ninja? Anyone who knows the server and musician identity "
                   "can derive the viewing link, even outside the jam. Use only in public test rooms. "
                   "Future clicks will start sharing immediately."), QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (answer != QMessageBox::Yes || !room || room != before) { reset(); return; }
            settings.setValue("publicWarningAccepted", true);
        }
        options->setEnabled(false);
        button->setText(tr("Stop"));
        preview->setVisible(!receiveOnly);
        button->setToolTip(tr("Stop live video"));
        timer.start();
        process.start(helper, QStringList() << (receiveOnly ? "--receive" : "--embedded")
                      << QString::number(QCoreApplication::applicationPid()));
    }

public:
    explicit Session(QPushButton *control, const QString &exe = executable(), bool listen = false)
        : QObject(control), button(control), helper(exe), receiveOnly(listen)
    {
        auto *panel = control->parentWidget();
        preview = new QWidget(panel ? panel : control);
        preview->setObjectName("localVideoPreview");
        preview->setFixedHeight(92);
        preview->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
        options = new QToolButton(panel ? panel : control);
        options->setText(tr("Video settings"));
        options->setToolTip(tr("Stop video to change mode"));
        options->setPopupMode(QToolButton::InstantPopup);
        auto *menu = new QMenu(options);
        options->setMenu(menu);
        auto *modes = new QActionGroup(menu);
        for (bool only : {true, false}) {
            auto *action = menu->addAction(only ? tr("Receive only") : tr("Camera + receive"));
            modes->addAction(action);
            action->setCheckable(true);
            action->setChecked(receiveOnly == only);
            connect(action, &QAction::triggered, this, [this, only] {
                if (process.state() != QProcess::NotRunning) return;
                receiveOnly = only;
                reset();
            });
        }
        menu->addSeparator();
        externalClient = menu->addAction(tr("Use external video client"));
        externalClient->setCheckable(true);
        const QString key = listen ? "externalClientVst3" : "externalClientStandalone";
        QSettings settings(QSettings::IniFormat, QSettings::UserScope, "JamTaba Revival", "ExternalVideo");
        externalClient->setChecked(settings.value(key, false).toBool());
        modes->setEnabled(!externalClient->isChecked());
        connect(externalClient, &QAction::toggled, this, [this, modes, key](bool enabled) {
            QSettings prefs(QSettings::IniFormat, QSettings::UserScope, "JamTaba Revival", "ExternalVideo");
            prefs.setValue(key, enabled);
            modes->setEnabled(!enabled);
            stop();
        });
        if (panel && panel->layout()) {
            panel->layout()->addWidget(preview);
            panel->layout()->addWidget(options);
        }
        timer.setInterval(250);
        button->setCheckable(true);
        reset();
        connect(button, &QPushButton::clicked, this, [this](bool on) { if (on) start(); else stop(); });
        connect(&timer, &QTimer::timeout, this, [this] { sendLayout(); });
        connect(&process, &QProcess::started, this, [this] { if (!stopping) sendLayout(); });
        connect(&process, static_cast<void(QProcess::*)(int,QProcess::ExitStatus)>(&QProcess::finished),
                this, [this](int code, QProcess::ExitStatus status) {
            const bool failed = !stopping && (code || status == QProcess::CrashExit);
            reset();
            if (failed) QMessageBox::warning(button, tr("Video"), tr("Video helper exited unexpectedly. Check WebView2."));
        });
        connect(&process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
            if (error != QProcess::FailedToStart) return;
            reset();
            QMessageBox::warning(button, tr("Video"), process.errorString());
        });
    }

    ~Session() override
    {
        process.disconnect(this);
        if (process.state() != QProcess::NotRunning) process.kill();
    }

    void join(QWidget *page, const QString &host, quint16 number, const QString &name)
    {
        room = page;
        server = host;
        port = number;
        publisher = stream(server, port, name);
        if (!stopping) reset();
    }

    void leaveIfCurrent(QWidget *page)
    {
        if (room == page) leave();
    }

    void leave()
    {
        room.clear();
        publisher.clear();
        stop();
    }

    void stop()
    {
        if (process.state() == QProcess::NotRunning) { reset(); return; }
        if (stopping) return;
        stopping = true;
        timer.stop();
        button->setEnabled(false);
        process.write("STOP\n");
        process.closeWriteChannel();
        QTimer::singleShot(2000, this, [this] { if (stopping) process.kill(); });
    }
};
}
