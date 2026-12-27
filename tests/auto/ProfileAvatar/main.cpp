#include "../../../src/Common/loginserver/ProfileAvatar.h"
#include <QCoreApplication>
#include <QDebug>

#define CHECK(expr) do { if (!(expr)) qFatal("Check failed: %s", #expr); } while (false)

int main(int argc, char** argv)
{
    QCoreApplication app(argc, argv);
    // A four-pixel square alternating red and blue forever.
    const auto gif = QByteArray::fromBase64(
        "R0lGODlhBAAEAPAAAP8AAAAAACH/C05FVFNDQVBFMi4wAwEAAAAh+QQACgAAACwAAAAABAAEAAAC"
        "BISPCQUAIfkEABQAAAAsAAAAAAQABACAAAD/AAAAAgSEjwkFADs=");
    const auto avatar = login::decodeAvatar(gif);
    CHECK(avatar.extra.size() == 1);
    CHECK(avatar.first.size() == QSize(80,80));
    CHECK(avatar.frame(0).pixelColor(40,40) == QColor(Qt::red));
    CHECK(avatar.frame(1).pixelColor(40,40) == QColor(Qt::blue));
    CHECK(avatar.delays == QVector<int>({100,200}));
    CHECK(avatar.repeats == -1);
    CHECK(login::decodeAvatar("invalid").isNull());
    auto tooWide = gif;
    tooWide[7] = 32;
    CHECK(login::decodeAvatar(tooWide).isNull());
    for (auto format : {"PNG","JPEG"}) {
        QBuffer buffer;
        buffer.open(QIODevice::WriteOnly);
        CHECK(avatar.first.save(&buffer,format));
        const auto still = login::decodeAvatar(buffer.data());
        CHECK(!still.isNull() && still.extra.isEmpty());
    }
    qInfo() << "Profile avatar checks passed";
}
