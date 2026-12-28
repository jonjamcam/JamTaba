# Standalone VST3 host development

## Standalone

Standalone scans VST3 automatically on first launch. A completed scan is cached even when it finds no plug-ins. A cancelled or failed first scan retries on the next launch. After installing new plug-ins, choose **Scan plugins** in the VST tab of Preferences. VST3 discovery
includes standard folders automatically, then VST2 scans configured folders.
Open an empty input FX slot and select an effect or instrument from the alphabetical list.
Entries show V2, V3 or AU (macOS). Only scan trusted directories. Discovery runs
in separate worker processes with the user's permissions. Loaded plug-ins
run inside JamTaba and a faulty plug-in can crash the application.

The host supports stereo 32-bit float audio effects and instruments with native HWND,
NSView or X11 editors. Linux editors require the Qt xcb backend. On Wayland
use XWayland with `QT_QPA_PLATFORM=xcb`. Extra buses are disabled. MIDI output, sidechain
routing and plug-in delay compensation are outside this implementation.
The Windows, Linux x86_64 and Universal macOS standalone build scripts enable
the host. Linux and macOS use `PROJECTS/Standalone/host-sdk.sh` to fetch
the same pinned interfaces as Windows.

## Playing a VST3 instrument

Run **Preferences → VST → Scan plugins** again to discover instruments.
Enable the keyboard in MIDI preferences. On an empty local track with no
input, load the instrument in the first FX slot. Check the selected MIDI
device and channel on the track. Add audio effects in subsequent slots.

The host uses the first event input and one stereo output. Notes, velocity
and polyphonic pressure are delivered at the start of the audio block.
Pitch bend, channel pressure and CCs such as sustain require the instrument
to expose VST3 MIDI mappings.

## Developer build

```powershell
git clone https://github.com/steinbergmedia/vst3_pluginterfaces.git C:/jt/host/pluginterfaces
git -C C:/jt/host/pluginterfaces checkout --detach 31d6eeba6daaa3e2a8bfbe3e7a90ca0b7fbfbc1c
./PROJECTS/Standalone/build-win64.ps1 -Vst3HostSdk C:/jt/host
./package/VstScanner.exe --vst3-list
```

Explicit paths after the switch replace the defaults unless you pass `--defaults`.

- Windows searches `%CommonProgramFiles%/VST3` and `%LOCALAPPDATA%/Programs/Common/VST3`.
- Linux searches `~/.vst3`, `/usr/lib/vst3` and `/usr/local/lib/vst3`.
- macOS searches `~/Library/Audio/Plug-Ins/VST3` and `/Library/Audio/Plug-Ins/VST3`.

Each JT-VST3 line contains JSON for one module. Use the outer module path and
the 16 raw factory class ID bytes together as the identity. Names are display
metadata. Factory2 metadata must advertise Fx, Instrument or Synth. Unclassified legacy factories
are currently skipped. The worker timeout is 15 seconds per module.

## Acceptance checks on each platform

- On Windows start with an empty folder list and a VST2 DLL in Program Files/VstPlugins. Confirm the folder appears once and the plug-in is available without a manual scan. Repeat with a missing legacy installer folder and a duplicate native VSTPluginsPath. A saved custom folder list should remain unchanged.

- Switch from mono audio to MIDI. Play a chord and check both stereo channels.
  Release the keys, then bypass while holding a note and release it during
  bypass. Confirm the note stays silent when the instrument is enabled again.

- Load VST2 and VST3 effects into one chain. Compare bypass, move up/down
  and removal using effects whose order changes the sound.
- Open and resize the native editor, change a parameter, close and reopen.
  Check keyboard focus and verify the sound tracks edits.
- Restart with saved input effects. Confirm class identity, order, bypass
  and parameter state. Repeat with a missing module.
- Change audio buffer size and sample rate. Check audio continuity and CPU.
- Verify an existing VST2-only configuration still loads.

## Regression fixture

Build tests/auto/Vst3Scan/factory.cpp as a shared library twice with the host
SDK include root. Define TEST_FAILURE for the second build. Run
`python tests/auto/Vst3Scan/check.py scanner normal-library broken-library`.
The scanner can be the Windows executable or a Qt Core harness compiled from
tests/auto/Vst3Scan/main.cpp and src/Scanners/VstScanner/Vst3Scan.cpp.
The harness exercises factory enumeration and worker isolation without ASIO.

The isolated host fixture uses tests/auto/Vst3Host/gain.cpp as a shared
library named Gain.vst3. Redirect scanner --vst3-list Gain.vst3 (using the
absolute module path) to a file and pass that file to the main.cpp harness.
Link Qt5 Widgets, Vst3Plugin.cpp, Plugins.cpp, PluginDescriptor.cpp,
AudioNodeProcessor.cpp, SamplesBuffer.cpp, MidiMessage.cpp and the moc output of Plugins.h.
The fixture checks the catalog, state, editor lifecycle, parameter delivery,
inactive bus pointers and stereo processing across varying block sizes.
Its synthetic editor cannot verify real HWND embedding or ASIO behavior.
