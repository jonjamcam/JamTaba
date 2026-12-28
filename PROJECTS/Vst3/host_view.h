#pragma once
#ifdef _WIN32
#include <windows.h>
using HostView = HWND;
#else
// VST3 passes an unowned NSView*. Keep Cocoa out of the SDK translation unit.
using HostView = void*;
// Internal key values shared by the VST3 view and the Qt text adapter.
enum { VK_BACK=8, VK_RETURN=13, VK_ESCAPE=27, VK_END=35, VK_HOME=36, VK_LEFT=37,
       VK_RIGHT=39, VK_DELETE=46 };
#endif
