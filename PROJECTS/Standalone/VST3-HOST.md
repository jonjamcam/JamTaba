# Standalone VST3 host development

## Discovery milestone

The Windows x64 scanner has an opt-in diagnostic mode. The existing VST2 scan
and effect menu are unchanged. No code from the VST3 scanner runs on the mixer
thread. This mode reports metadata candidates only. It does not activate DSP
or prove a plug-in accepts stereo audio. The probe runs with the user's
permissions. Process isolation contains crashes and hangs but is not a security
sandbox. Only scan trusted directories.

Use the MIT-licensed Steinberg pluginterfaces revision
`31d6eeba6daaa3e2a8bfbe3e7a90ca0b7fbfbc1c` from VST3 3.8.0. The existing
JamTaba VST3 export project uses its own SDK and stays independent.

In a Windows x64 developer shell with the usual build dependencies installed:

```powershell
git clone https://github.com/steinbergmedia/vst3_pluginterfaces.git C:/jt/host/pluginterfaces
git -C C:/jt/host/pluginterfaces checkout --detach 31d6eeba6daaa3e2a8bfbe3e7a90ca0b7fbfbc1c
./PROJECTS/Standalone/build-win64.ps1 -Vst3HostSdk C:/jt/host
./package/VstScanner.exe --vst3-list
```

Explicit paths after the switch replace the defaults. The default roots are
`%CommonProgramFiles%/VST3` and `%LOCALAPPDATA%/Programs/Common/VST3`.
Each JT-VST3 line contains JSON for one module. Use the outer module path and
the 16 raw factory class ID bytes together as the identity. Names are display
metadata. Factory2 metadata must advertise Fx. Unclassified legacy factories
are currently skipped. The worker timeout is 15 seconds per module.

## Integration audit and remaining work

* Discovery uses the external VstScanner executable. Keep the JSON protocol
  separate from PluginFinder's VST2 line parser. Buffer partial lines, support
  cancellation and the blacklist, and only promote validated candidates to
  the slot menu. Preserve existing numeric category values and old saved slots.
* FxPanelItem passes serialized PluginDescriptor values to
  MainControllerStandalone::createPluginInstance. Introduce a separate VST3
  adapter deriving from audio::Plugin. Keep all class IDs even for identical
  names in the same bundle. Do not use the display name as the restore key.
* MainWindowStandalone::restoreLocalSubchannelPluginsList currently restores
  after addPlugin starts and inserts the processor. Restore the VST3 component
  and controller before activation and before publishing it to the audio thread.
  Version and bound the state blobs. Handle missing modules and class IDs.
* AudioNode chains effects before the input fader and skips bypassed slots.
  Negotiate main stereo buses and 32-bit processing, reject MIDI-only devices,
  disable unused buses, and preallocate buffers and parameter queues before
  activation. Respect changing ASIO block lengths. Avoid allocations, module
  loading, GUI calls and state serialization in process(). Retire processors
  outside the callback. No latency compensation exists in this chain. Report
  plug-in delay and handle latency changes before claiming timing parity.
* Use the native HWND editor and controller connection points. Test resize,
  focus, reopening, automation, sample rate changes, removal, reordering,
  and state recall in another session with actual Windows effects.

## Regression fixture

Build tests/auto/Vst3Scan/factory.cpp as a shared library twice with the host
SDK include root. Define TEST_FAILURE for the second build. Run
`python tests/auto/Vst3Scan/check.py scanner normal-library broken-library`.
The scanner can be the Windows executable or a Qt Core harness compiled from
tests/auto/Vst3Scan/main.cpp and src/Scanners/VstScanner/Vst3Scan.cpp.
The harness exercises factory enumeration and worker isolation without ASIO.
