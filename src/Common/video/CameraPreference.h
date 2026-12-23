#pragma once

#include <QSettings>

// Camera IDs belong to this machine, never to a portable DAW project.
// An empty ID means off. Keep the two clients independent.
namespace cameraPreference {
inline QString device(const QString &client)
{
    QSettings settings(QSettings::IniFormat, QSettings::UserScope,
                       QStringLiteral("JamTaba Revival"), QStringLiteral("Camera"));
    return settings.value(client).toString();
}

inline void remember(const QString &client, const QString &device)
{
    QSettings settings(QSettings::IniFormat, QSettings::UserScope,
                       QStringLiteral("JamTaba Revival"), QStringLiteral("Camera"));
    settings.setValue(client, device);
}
}
