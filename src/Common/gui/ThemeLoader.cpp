#include "ThemeLoader.h"
#include <QFile>
#include <QHash>
#include <QDir>
#include <QDebug>
#include <QFontDatabase>
#include <QRegularExpression>

using theme::Loader;

// The resource prefix repeats the original path below each theme name.
static QString bundledRoot(const QString &name)
{
    return QStringLiteral(":/css/themes/") + name + "/css/themes";
}

static bool hasStyles(const QString &root, const QString &name, const QStringList &sections)
{
    const QDir dir(QDir(root).filePath(name));
    for (const auto &section : sections) {
        const QFileInfo file(dir.filePath(section));
        if (file.isFile() && file.isReadable() && file.size() > 0)
            return true;
    }
    return false;
}

QStringList Loader::getAvailableThemes(QString themesDir)
{
    const auto flags = QDir::Dirs | QDir::NoDotAndDotDot;
    QStringList names = QDir(":/css/themes").entryList(flags);
    for (const auto &name : QDir(themesDir).entryList(flags)) {
        if (!names.contains(name) && canLoad(themesDir, name))
            names.append(name);
    }
    names.sort(Qt::CaseInsensitive);
    return names;
}

bool Loader::canLoad(const QString &themesDir, const QString &themeName)
{
    if (themeName.isEmpty() || themeName == "." || themeName == ".." ||
        themeName.contains('/') || themeName.contains('\\') || themeName.contains(':'))
        return false;
    const auto sections = getThemeSectionNames();
    return hasStyles(themesDir, themeName, sections) ||
           hasStyles(bundledRoot(themeName), themeName, sections);
}

QString Loader::loadCSS(QString themeDir, QString themeName, bool includeEdits)
{
    // first load the common CSS shared by all themes
    QString commonCSSDir(":/css/");
    QString commonCSSName("common");
    QString commonCss = Loader::loadThemeCSSFiles(commonCSSDir, commonCSSName);

    // load the theme and merge with common CSS
    if (!canLoad(themeDir, themeName))
        return ""; // can't load the theme CSS

    if (!hasStyles(themeDir, themeName, getThemeSectionNames()))
        themeDir = bundledRoot(themeName);
    QString themeCss = Loader::loadThemeCSSFiles(themeDir, themeName);
    if (themeCss.isEmpty())
        return ""; // can't load the theme CSS


    // Older user theme folders retain their original Dialogs.css across upgrades.
    if (!themeCss.contains(QStringLiteral("#tabSync")))
        themeCss.replace(QStringLiteral("PreferencesDialog #tabMidi,"),
                         QStringLiteral("PreferencesDialog #tabMidi, PreferencesDialog #tabSync,"));

    resolveRelativeImagePaths(themeCss, QDir(themeDir).absoluteFilePath(themeName));

    loadFonts(themeDir, themeName);

    if (includeEdits)
        themeCss += loadEdits(themeDir, themeName);
    return commonCss + themeCss;
}

QString Loader::loadEdits(const QString& themeDir, const QString& themeName)
{
    if (!canLoad(themeDir, themeName)) return {};
    QFile edits(QDir(themeDir).filePath(themeName + "/Editor.css"));
    if (!edits.open(QIODevice::ReadOnly)) return {};
    QString css = QString::fromUtf8(edits.readAll());
    resolveRelativeImagePaths(css, QDir(themeDir).absoluteFilePath(themeName));
    return "\n" + css;
}

void Loader::loadFonts(QString themesDir, const QString &themeName)
{
    QDir themeDir(QDir(themesDir).absoluteFilePath(themeName));
    if (!themeDir.exists()) {
        qCritical() << "Theme dir not exists! " << themeDir.absolutePath();
        return;
    }

    QDir fontsDir(themeDir.absoluteFilePath("fonts"));
    if (!fontsDir.exists()) {
        return;
    }

    auto fonts = fontsDir.entryList(QDir::Files | QDir::NoDotAndDotDot);
    static QHash<QString, int> registeredFonts;
    for (const auto &fontFile : fonts) {
        const QString path = fontsDir.absoluteFilePath(fontFile);
        if (registeredFonts.contains(path) &&
            !QFontDatabase::applicationFontFamilies(registeredFonts.value(path)).isEmpty())
            continue;
        const int fontID = QFontDatabase::addApplicationFont(path);
        if (fontID >= 0)
            registeredFonts.insert(path, fontID);
        else
            qCritical() << "Can't load the font" << fontFile;
    }
}

void Loader::resolveRelativeImagePaths(QString &styleSheet, const QString &imagesPath)
{
    QRegularExpression regex("(url[ ]?\\(['\"]?)([^:^'].+)(\\))");

    styleSheet.replace(regex, "\\1" + imagesPath + "\\2\\3");
}

QString Loader::loadThemeCSSFiles(QString themesBaseDir, const QString &themeName)
{
    QDir baseDir(themesBaseDir);
    if (!baseDir.exists()) {
        qCritical() << "ThemesBaseDir directory not exists! (" << baseDir.absolutePath() << ")";
        return "";
    }

    QDir themeDir(baseDir.absoluteFilePath(themeName));
    if (!themeDir.exists()) {
        qCritical() << "Theme directory not exists! (" << themeDir << ")";
        return "";
    }

    QString themeCSS = "";
    QStringList themeSectionNames = getThemeSectionNames();
    foreach (const QString &sectionName, themeSectionNames) {
        QFile sectionFile(themeDir.absoluteFilePath(sectionName));
        if (sectionFile.exists()) {
            if (sectionFile.open(QFile::ReadOnly))
                themeCSS += sectionFile.readAll();
            else
                qCritical() << "Can't open " << QFileInfo(sectionFile).absoluteFilePath() << sectionFile.errorString();
        }
    }

    return themeCSS;
}


QStringList Loader::getThemeSectionNames()
{
    QStringList themeSections;
    themeSections << "General.css"
                  << "MainWindow.css"
                  << "Dialogs.css"
                  << "PublicRooms.css"
                  << "BaseTrack.css"
                  << "LocalTrack.css"
                  << "NinjamWindow.css"
                  << "Chat.css"
                  << "Chords.css";

    return themeSections;
}
