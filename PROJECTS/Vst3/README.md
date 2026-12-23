# JamTaba Revival 1.2 • Build 63

Windows x64 VST3 source based on [JamTaba](https://github.com/elieserdejesus/JamTaba) by Elieser de Jesus and contributors. See the [original README](../../README.md) for project credits and licensing.

This branch contains the Build 63 plugin and shared source changes. The plugin factory URL points to this public fork. The export has not been rebuilt. No binaries, private development history or build workflows are included.

## Build structure

Use the Qt 5 static MSVC x64 toolchain and the matching libraries referenced in ActivePluginCore.pro and CMakeLists.txt. Supply the Steinberg VST3 SDK separately.

1. Configure ActivePluginCore.pro with qmake in a separate build directory and build the release JamTabaPluginCore.lib.
2. Configure this directory with CMake for Visual Studio 2022 x64. Set VST3_SDK_ROOT to the SDK checkout, CMAKE_PREFIX_PATH to the Qt prefix and PLUGIN_CORE_LIB to the absolute path of the library from step 1.
3. Build the release configuration and check the plugin with the Steinberg validator before loading it in a host.
