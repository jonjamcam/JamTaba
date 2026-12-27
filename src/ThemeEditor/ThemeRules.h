#pragma once
#include <QtCore>
#include "ThemeLoader.h"

namespace themeRules {
struct Entry {
    QString category, selector, property, value;
    QString key() const { return "css|" + selector + "|" + property; }
};
using Index = QMap<QString,Entry>;

inline QString category(const QString& selector, const QString& section)
{
    const auto s = selector.toLower();
    if (s.contains("loop") || s.contains("layer")) return "Looper";
    if (s.contains("chat") || section=="Chat") return "Chat";
    if (s.contains("interval") || s.contains("metronome") || s.contains("beat")) return "Metronome";
    if (s.contains("slider") || s.contains("peakindicator")) return "Faders and meters";
    if (s.contains("jamroom") || section=="PublicRooms") return "Lobby";
    if (s.contains("local") || s.contains("xmit") || section=="LocalTrack") return "Local tracks";
    if (s.contains("ninjamtrack") || s.contains("trackgroup") || section=="BaseTrack") return "Remote tracks";
    if (s.contains("button") || s.contains("pressed") || s.contains("disabled")) return "Button states";
    if (section=="MainWindow" || section=="NinjamWindow") return "Room and main window";
    return section;
}

// Read the shared defaults first, then the selected theme. Preserve selector
// spelling, including pseudo-states, child combinators and attribute filters.
inline void collect(Index& index, const QString& section, QString css)
{
    static const QRegularExpression comments("/\\*.*?\\*/", QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression blocks("([^{}]+)\\{([^{}]*)\\}");
    css.remove(comments);
    auto matches = blocks.globalMatch(css);
    while (matches.hasNext()) {
        const auto match = matches.next();
        for (auto selector : match.captured(1).split(',')) {
            selector = selector.simplified();
            if (selector.isEmpty()) continue;
            const auto group = category(selector,section);
            for (const auto& line : match.captured(2).split(';')) {
                const int pos = line.indexOf(':');
                if (pos <= 0) continue;
                Entry item{group,selector,line.left(pos).trimmed(),line.mid(pos+1).simplified()};
                if (!item.value.isEmpty()) index.insert(item.key(), item);
            }
        }
    }
}

inline Index inventory(const QDir& theme)
{
    Index index;
    for (const auto& dir : {QDir(":/css/common"), theme}) {
        for (const auto& section : theme::Loader::getThemeSectionNames()) {
            QFile file(dir.filePath(section));
            if (file.open(QIODevice::ReadOnly))
                collect(index, QFileInfo(section).baseName(), QString::fromUtf8(file.readAll()));
        }
    }
    return index;
}

inline bool valid(const QString& value)
{
    return !value.trimmed().isEmpty() && !value.contains(QRegularExpression("[{};\\r\\n]"))
        && !value.contains("/*") && !value.contains("*/");
}

inline QString render(const QMap<QString,QString>& values)
{
    QString out;
    for (auto it=values.cbegin(); it!=values.cend(); ++it) {
        if (!it.key().startsWith("css|")) continue;
        const auto parts = it.key().split('|');
        if (parts.size()!=3 || !valid(parts[1]) || !valid(parts[2]) || !valid(it.value())) continue;
        out += parts[1] + " { " + parts[2] + ": " + it.value() + "; }\n";
    }
    return out;
}
}
