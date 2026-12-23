# JamTaba Revival 1.2 • Windows VST3 Build 64

**Windows x64 compiled and Steinberg validated. REAPER testing pending.** See the [Build 64 report and checklist](BUILD64.md). Based on [JamTaba](https://github.com/elieserdejesus/JamTaba) by Elieser de Jesus and contributors. See the [original README](../../README.md) for credits and licensing. [Build 63 source](https://github.com/jonjamcam/JamTaba/tree/revival-build-63) remains available separately.

This revision integrates the looper into the VST3 editor and adds Metronome, Looper and Remember preferences.

## Windows x64 build

Use a fresh checkout and Visual Studio 2022 x64 Developer PowerShell with CMake and nmake. Provide a compatible static Qt 5.15.2 MSVC installation and a recursive Steinberg VST3 SDK checkout (v3.7.14_build_55). Stage the matching dependency headers under libs/includes and static libraries under libs/static/win64-msvc as referenced by ActivePluginCore.pro, ../Jamtaba-common.pri and CMakeLists.txt. The toolchain and libraries are external prerequisites.

From the repository root run:

~~~powershell
./PROJECTS/Vst3/build-win64.ps1 -QtRoot C:/qt-static -SdkRoot C:/sdk
~~~

The script builds the Qt core, links the VST3 bundle and runs the Steinberg validator. The output is build-vst3-win64/VST3/Release/JamTabaRevival.vst3. No dependencies are downloaded by the script.

## Host checks

In a private room test looper recording, playback and clearing. Reopen the editor and verify preference persistence. Check independent inputs, metronome routing to outputs 3/4, transport and tempo changes, and turning Transmit off with another client connected.
