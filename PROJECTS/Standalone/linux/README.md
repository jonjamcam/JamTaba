# Linux standalone preparation

The initial target is an x86-64 desktop with Qt 5.15, C++17, PortAudio
with ALSA support, and ALSA MIDI. The bundled VST host header is for
legacy 64-bit plug-ins. VstScanner is a helper, not a VST3 plug-in.

## Staging

Set JAMTABA_LINUX_DEPS to an absolute prefix containing include/ and lib/.
Use matching headers and position-independent static archives for PortAudio,
Ogg, Vorbis, FFmpeg 4.x with x264, x264 and miniupnpc with the five-argument
UPNP_GetValidIGD API. The archive list is in standalone.pri. Minimp3 and
RtMidi come from the repository. Without a prefix the project looks under
libs/includes and libs/static/linux64.

Run ./check-deps.sh with the prefix set to inspect headers and ELF machine
types without building. This does not establish link compatibility.
The system also needs ALSA and zlib development files and Qt Core, GUI,
Widgets, Network, WebSockets, Concurrent, Multimedia and MultimediaWidgets.
Qt and system libraries can still be shared. Check dependency licenses,
source availability and runtime imports before distributing a package.

## Future verification

Once a build is authorized, use PROJECTS/Jamtaba.pro with the Linux Qt kit
and a fresh shadow directory. Keep Jamtaba2 and VstScanner in the same
directory. Verify startup with no sound card, system defaults and explicit
devices. Check MIDI, room playback and transmission, legacy plug-in scanning,
and the preference and routing checks in ../BUILD65.md.
