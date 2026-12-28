#pragma once
#include <QStringList>

namespace vst3scan {
// Arguments exclude the executable name. Each module is loaded in a fresh process.
int run(const QStringList& arguments);
}
