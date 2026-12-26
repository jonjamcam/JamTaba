#pragma once
#include <QCheckBox>
#include <QDesktopServices>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHostAddress>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
#include <QUrlQuery>
#include <QVBoxLayout>
#include <functional>

namespace externalVideo {
inline QString suggestedRoom(QString host, int port)
{
    host = host.trimmed().toLower();
    if (host == "localhost" || host.contains(':') || !QHostAddress(host).isNull())
        return {};
    QString label = host.section('.', 0, 0);
    label.replace(QRegularExpression("[^a-z0-9]+"), "_");
    return label.isEmpty() ? QString() : label + "_" + QString::number(port);
}

inline QUrl roomUrl(const QString &room, int delayMs)
{
    QUrl url("https://vdo.ninja/alpha/");
    QUrlQuery query("noaudio=1&chunked=1200&chunkbitrate=1200&chunkindex=1&chunknack=1&chunkadapt=bitrate&chunkbufferadaptive=0&chunkbufferceil=180000&buffer2=0");
    query.addQueryItem("room", room);
    query.addQueryItem("buffer", QString::number(delayMs));
    url.setQuery(query);
    return url;
}

// Browser owns the camera and remains open independently of the DAW.
inline void show(QWidget *parent, const QString &host, int port, int bpm, int bpi,
                 std::function<bool()> available)
{
    auto *dialog = new QDialog(parent);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(QObject::tr("VDO.Ninja • Experimental"));
    auto *layout = new QVBoxLayout(dialog);
    layout->addWidget(new QLabel(QObject::tr("Video room name shared by all musicians"), dialog));
    auto *room = new QLineEdit(suggestedRoom(host, port), dialog);
    room->setMaxLength(64);
    layout->addWidget(room);
    const int delay = bpm > 0 ? qRound(60000.0 * bpi / bpm) : 0;
    auto *buffer = new QCheckBox(QObject::tr("Request a fixed one-interval delay (%1 ms)").arg(delay), dialog);
    buffer->setEnabled(delay > 0 && delay <= 180000);
    layout->addWidget(buffer);
    auto *note = new QLabel(QObject::tr("Anyone with the room name may join. Use a unique name for testing. "
        "Turn off JamTaba’s camera first. The browser handles video only. Close its tab when leaving the jam. "
        "Reopen after tempo changes."), dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, dialog);
    auto *launch = buttons->addButton(QObject::tr("Open in browser"), QDialogButtonBox::AcceptRole);
    layout->addWidget(buttons);
    QObject::connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);
    QObject::connect(launch, &QPushButton::clicked, dialog, [=] {
        const auto name = room->text().trimmed();
        if (!QRegularExpression("^[A-Za-z0-9_-]{1,64}$").match(name).hasMatch()) {
            note->setText(QObject::tr("Enter a room name using letters, numbers, underscores or hyphens."));
            return;
        }
        if (!available()) {
            note->setText(QObject::tr("Join a jam and turn off the JamTaba camera before launching."));
            return;
        }
        if (QDesktopServices::openUrl(roomUrl(name, buffer->isChecked() ? delay : 0)))
            dialog->accept();
        else
            note->setText(QObject::tr("Could not launch the default browser."));
    });
    dialog->open();
}
}

#ifdef Q_OS_WIN
#include <QCoreApplication>
#include <QFileInfo>
#include <QMessageBox>
#include <QProcess>
#include <QTimer>

namespace externalVideo {
// The host sends one line per layout change, never video frames or audio.
inline QWidget *surface(QWidget *parent, const QString &name)
{
    auto *tile = new QWidget(parent);
    tile->setObjectName("externalVideoSurface");
    tile->setProperty("peer", name.section('@', 0, 0));
    tile->setFixedHeight(84);
    tile->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    tile->hide();
    return tile;
}

inline void install(QWidget *page, QPushButton *button, std::function<QString()> identity)
{
    const QString exe = qEnvironmentVariable("LOCALAPPDATA") + "/JamTabaVideo/JamTabaVideo.exe";
    auto *process = new QProcess(page);
    auto *timer = new QTimer(process);
    timer->setInterval(250);
    auto reset = [=] {
        timer->stop();
        for (auto *tile : page->findChildren<QWidget*>("externalVideoSurface"))
            tile->hide();
        button->setText("VDO.Ninja");
        button->setEnabled(true);
        process->setProperty("lastLayout", QByteArray());
    };
    QObject::connect(process, static_cast<void(QProcess::*)(int,QProcess::ExitStatus)>(&QProcess::finished),
                     page, reset);
    QObject::connect(process, &QProcess::errorOccurred, page, [=](QProcess::ProcessError error) {
        if (error == QProcess::FailedToStart) {
            reset();
            QMessageBox::warning(page, "JamTaba Video", process->errorString());
        }
    });
    QObject::connect(timer, &QTimer::timeout, page, [=] {
        if (process->state() != QProcess::Running || process->bytesToWrite()) return;
        const auto name = identity();
        if (name.isEmpty()) {
            button->click();
            return;
        }
        QByteArray line = name.section('@', 0, 0).toUtf8().toBase64();
        int count = 0;
        for (auto *tile : page->findChildren<QWidget*>("externalVideoSurface")) {
            if (!tile->property("vertical").toBool() || count >= 12) {
                tile->hide();
                continue;
            }
            tile->show();
            if (!tile->isVisible()) continue;
            ++count;
            line += ' ';
            line += QByteArray::number(qulonglong(tile->winId()));
            line += ':';
            line += tile->property("peer").toString().toUtf8().toBase64();
        }
        if (line == process->property("lastLayout").toByteArray()) return;
        process->setProperty("lastLayout", line);
        process->write(line + '\n');
    });
    QObject::connect(button, &QPushButton::clicked, page, [=] {
        if (process->state() != QProcess::NotRunning) {
            timer->stop();
            button->setEnabled(false);
            process->write("STOP\n");
            process->closeWriteChannel();
            QTimer::singleShot(2000, process, [=] {
                if (!timer->isActive() && process->state() != QProcess::NotRunning) process->kill();
            });
            return;
        }
        if (identity().isEmpty()) {
            QMessageBox::information(page, "JamTaba Video", QObject::tr("Join a room and turn off the JamTaba camera first."));
            return;
        }
        if (!QFileInfo::exists(exe)) {
            QMessageBox::information(page, "JamTaba Video", QObject::tr("Extract the video helper to %1").arg(exe));
            return;
        }
        button->setText(QObject::tr("Stop video"));
        timer->start();
        process->start(exe, QStringList() << "--host" << QString::number(QCoreApplication::applicationPid()));
    });
}
}
#endif
