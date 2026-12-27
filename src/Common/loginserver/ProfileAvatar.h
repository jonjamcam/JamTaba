#pragma once
#include <QBuffer>
#include <QRegularExpression>
#include <QUrl>
#include <QImageReader>
#include <QVector>
#include <QtEndian>

namespace login {
inline QString avatarRequestPath(const QString& path)
{
    // The directory uses HTTP. Only accept relative image paths on Ninbot.
    static const QRegularExpression allowed(QStringLiteral(
        R"rx(\Afiles/(?:pictures/|users/[A-Za-z0-9_ .-]+/uploads/)[A-Za-z0-9_ .()~\[\]-]+\.(?:png|jpe?g|gif)\z)rx"),
        QRegularExpression::CaseInsensitiveOption);
    if (path.size() <= 300 && !path.contains("..") && allowed.match(path).hasMatch())
        return QString::fromLatin1(QUrl::toPercentEncoding(path, "/"));
    return {};
}

struct ProfileAvatar {
    QImage first;
    QVector<QImage> extra;
    QVector<int> delays;
    int repeats = 0;

    bool isNull() const { return first.isNull(); }
    const QImage& frame(int index) const { return index ? extra.at(index-1) : first; }
};

// Called only on the photo workers. Store composited thumbnails, never
// full-sized animation frames, and fall back to a still for oversized GIFs.
inline ProfileAvatar decodeAvatar(QByteArray bytes)
{
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::ReadOnly);
    QImageReader reader(&buffer);
    const auto format = reader.format();
    if (format != "png" && format != "jpeg" && format != "gif") return {};
    auto size = reader.size();
    // Qt can report the first frame's rectangle instead of the GIF canvas.
    if (format == "gif") {
        if (bytes.size() < 10) return {};
        const QSize canvas(qFromLittleEndian<quint16>(bytes.constData()+6),
                           qFromLittleEndian<quint16>(bytes.constData()+8));
        if (canvas.isEmpty()) return {};
        size = size.expandedTo(canvas);
    }
    if (size.isEmpty() || size.width() > 4096 || size.height() > 4096 ||
        size.width() * size.height() > 8000000) return {};
    reader.setAutoTransform(true);
    reader.setScaledSize(size.scaled(96, 96, Qt::KeepAspectRatio));
    auto readFrame = [&reader]() -> QImage {
        const auto image = reader.read();
        if (image.isNull()) return {};
        const int side = qMin(image.width(), image.height());
        return image.copy((image.width()-side)/2, (image.height()-side)/2, side, side)
            .scaled(80, 80, Qt::IgnoreAspectRatio, Qt::SmoothTransformation)
            .convertToFormat(QImage::Format_ARGB32_Premultiplied);
    };
    ProfileAvatar result;
    const int count = format == "gif" ? reader.imageCount() : 1;
    result.first = readFrame();
    if (result.isNull() || count < 2 || count > 120 ||
        qint64(count)*size.width()*size.height() > 32000000) return result;
    result.repeats = reader.loopCount();
    for (int i=1; i<count; ++i) {
        result.delays.append(qMax(40,reader.nextImageDelay()));
        const auto frame = readFrame();
        if (frame.isNull()) {
            result.extra.clear();
            result.delays.clear();
            return result;
        }
        result.extra.append(frame);
    }
    result.delays.append(qMax(40,reader.nextImageDelay()));
    return result;
}
}
