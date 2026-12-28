#include <QCoreApplication>
#include "../../../src/Scanners/VstScanner/Vst3Scan.h"

int main(int argc,char** argv)
{
    QCoreApplication app(argc,argv);
    return vst3scan::run(app.arguments().mid(1));
}
