// Pass a real Ogg Vorbis clip and an empty output directory. Run Cockos
// cliplogcvt on the resulting session to check interoperability.
#include "recorder/ClipSession.h"
#include <QCoreApplication>
#include <QRegularExpression>
#include <QDebug>
#include <cstdlib>
#define CHECK(x) do { if (!(x)) { qCritical() << #x; return EXIT_FAILURE; } } while (0)

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    CHECK(argc == 3);
    QFile source(app.arguments()[1]);
    CHECK(source.open(QIODevice::ReadOnly));
    const auto data = source.readAll();
    CHECK(data.startsWith("OggS"));
    QDir base(app.arguments()[2]);
    recorder::ClipSession session;
    CHECK(!session.start(source.fileName()));
    CHECK(session.error());
    CHECK(session.start(base.absolutePath()));
    session.interval(120, 16);
    session.local(0, data.left(100), true, false);
    session.local(1, data, true, true);
    session.queueRemote("José@host", 1, "guitar", data, 100);
    session.playRemote(99);
    session.interval(120, 16); // silent, even with late encoder output
    session.local(0, data.mid(100), false, true);
    session.interval(90, 12);
    session.playRemote(100);
    session.queueRemote("音楽@host", 0, "quoted\"\nname", data);
    session.playRemote();
    session.local(0, data.left(80), true, false); // unfinished
    session.stop();
    CHECK(!session.error());
    const auto dirs = base.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    CHECK(dirs.size() == 1);
    QDir dir(base.filePath(dirs.first()));
    QFile log(dir.filePath("clipsort.log"));
    CHECK(log.open(QIODevice::ReadOnly));
    QString text = QString::fromUtf8(log.readAll());
    text.replace(QRegularExpression("[0-9a-f]{32}"), "GUID");
    CHECK(text == "interval 1 120.00 16\nlocal GUID 1\nlocal GUID 0\n"
                  "interval 2 120.00 16\ninterval 3 90.00 12\n"
                  "user GUID \"José@host\" 1 \"guitar\"\n"
                  "user GUID \"音楽@host\" 0 \"quoted__name\"\nend\n");
    const auto files = dir.entryList({"*.ogg"},QDir::Files);
    CHECK(files.size()==4);
    for (const auto &file : files) {
        QFile clip(dir.filePath(file));
        CHECK(clip.open(QIODevice::ReadOnly) && clip.readAll()==data);
    }
    return 0;
}
