#include <QStandardPaths>
#include "Configurator.h"
bool Configurator::setUpForVst3(const QDir &root)
{
    if (!root.isAbsolute()) return false;
    baseDir = QDir(root.absoluteFilePath("Vst3Plugin"));
    const QDir local(QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation)).absoluteFilePath("JamTaba Revival"));
    cacheDir = QDir(local.absoluteFilePath(CACHE_FOLDER_NAME));
    presetsDir = createPresetsDir(baseDir);
    themesDir = QDir(local.absoluteFilePath(THEMES_FOLDER_NAME));
    createFoldersTree();
    if (!baseDir.exists() || !folderTreeExists()) return false;
    exportPrivateServersExampleFile();
    exportThemes();
    return true;
}
