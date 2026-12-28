#include "VstPluginScanner.h"
#ifdef JT_VST3_SCAN
#include "Vst3Scan.h"
#include <QCoreApplication>
#endif

int main(int argc, char *argv[])
{
#ifdef JT_VST3_SCAN
    if (argc > 1 && (qstrcmp(argv[1],"--vst3-list")==0 || qstrcmp(argv[1],"--vst3-probe")==0)) {
        QCoreApplication app(argc,argv);
        return vst3scan::run(app.arguments().mid(1));
    }
#endif
    VstPluginScanner scanner;
    scanner.start(argc, argv);
    return 0;
}
