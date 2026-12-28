#pragma once
#include <QDir>
#include <QStandardPaths>

namespace theme {
inline QDir library()
{
    const QDir data(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation));
    return QDir(data.filePath(QStringLiteral("Jamtaba Classic/Themes")));
}
}
