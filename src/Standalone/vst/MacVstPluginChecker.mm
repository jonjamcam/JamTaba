#include "VstPluginChecker.h"
#include <QFileInfo>
#import <Cocoa/Cocoa.h>
#import <mach/machine.h>

bool Vst::PluginChecker::isValidPluginFile(const QString &path)
{
    const QFileInfo file(path);
    if (!file.isBundle() || file.suffix().compare("vst", Qt::CaseInsensitive) != 0)
        return false;

    // In-process plug-ins must match this executable, including under Rosetta.
#if defined(__arm64__)
    const int cpu = CPU_TYPE_ARM64;
#elif defined(__x86_64__)
    const int cpu = CPU_TYPE_X86_64;
#else
#error Unsupported macOS scanner architecture
#endif
    @autoreleasepool {
        NSBundle *bundle = [NSBundle bundleWithPath:file.absoluteFilePath().toNSString()];
        return [[bundle executableArchitectures] containsObject:@(cpu)];
    }
}
