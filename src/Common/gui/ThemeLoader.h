#ifndef THEME_LOADER_H
#define THEME_LOADER_H

#include <QString>

namespace theme {

class Loader { // TODO a namespace? and about the private functions?

public:
    static QString loadCSS(QString themeDir, QString themeName, bool includeEdits = true);
    static QString loadEdits(const QString& themeDir, const QString& themeName);
    static QStringList getAvailableThemes(QString themesDir);
    static bool canLoad(const QString &themesDir, const QString &themeName);

    static QStringList getThemeSectionNames();
    static void resolveRelativeImagePaths(QString &styleSheet, const QString &imagesPath);

private:
    static QString loadThemeCSSFiles(QString themeDir, const QString &themeName);

    static void loadFonts(QString themesDir, const QString &themeName);
};

}//namespace

#endif
