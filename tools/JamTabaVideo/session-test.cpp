// Compile against Qt 5 Widgets in an isolated directory. This executable
// doubles as the helper to exercise the actual pipe without camera access.
#include "../../src/Common/gui/ExternalVideo.h"
#include <QApplication>
#include <QDir>
#include <QTemporaryDir>
#include <cstdio>
#include <cstdlib>

static void check(bool ok) { if (!ok) std::abort(); }

int main(int argc, char **argv)
{
    if (argc == 3 && QByteArray(argv[1]) == qgetenv("JT_MODE")) {
        QFile log(qEnvironmentVariable("JT_TEST_LOG"));
        check(log.open(QIODevice::WriteOnly));
        char line[4096];
        while (std::fgets(line, sizeof(line), stdin)) {
            log.write(line);
            if (QByteArray(line).trimmed() == "STOP") return 0;
        }
        return 1;
    }
    QApplication app(argc, argv);
    QTemporaryDir config;
    check(config.isValid());
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, config.path());
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, "JamTaba Revival", "ExternalVideo");
    settings.setValue("publicWarningAccepted", true);
    const auto logPath = config.filePath("session.log");
    qputenv("JT_TEST_LOG", logPath.toUtf8());
    const auto exe = externalVideo::executable();
    check(QDir().mkpath(QFileInfo(exe).absolutePath()));
    check(QFile::copy(QCoreApplication::applicationFilePath(), exe));

    QWidget room;
    QWidget panel;
    QVBoxLayout layout(&panel);
    QPushButton button(&panel);
    layout.addWidget(&button);
    const bool receive = argc == 2 && QByteArray(argv[1]) == "--listen";
    qputenv("JT_MODE", receive ? "--receive" : "--embedded");
    auto *session = new externalVideo::Session(&button,exe,receive);
    auto *preview = panel.findChild<QWidget*>("localVideoPreview");
    check(preview && preview->isHidden());
    check(!button.isEnabled());
    session->join(&room, "ninbot.com", 2053, "me@localhost");
    auto *tile = externalVideo::surface(&room);
    tile->setProperty("vertical", true);
    tile->setProperty("peer", "other@localhost");
    room.show();
    button.click();
    check(preview->isHidden() == receive);
    QTimer::singleShot(800, tile, [=] { tile->setProperty("vertical", false); });
    QTimer::singleShot(1400, tile, [=] { tile->setProperty("vertical", true); });
    QTimer::singleShot(2000, tile, [=] { delete tile; });
    QTimer::singleShot(2600, session, [=] { session->leave(); });
    QTimer::singleShot(3400, &app, &QApplication::quit);
    app.exec();
    check(!button.isEnabled() && !button.isChecked());
    QFile log(logPath);
    check(log.open(QIODevice::ReadOnly));
    auto lines = log.readAll().replace("\r", "").trimmed().split('\n');
    const auto mine = externalVideo::stream("NINBOT.COM", 2053, "me@localhost");
    const auto other = externalVideo::stream("ninbot.com", 2053, "other@localhost");
    check(mine != other && mine != externalVideo::stream("ninbot.com", 2054, "me@localhost"));
    auto expected = mine;
    if (!receive) expected += " " + QByteArray::number(qulonglong(preview->winId())) + ":" + mine;
    check(preview->isHidden());
    check(lines.size() == 5 && lines[0].startsWith(expected + " ") && lines[0].endsWith(":" + other));
    check(lines[1] == expected && lines[2] == lines[0] && lines[3] == expected && lines[4] == "STOP");
    check(QFile::remove(exe));
}
