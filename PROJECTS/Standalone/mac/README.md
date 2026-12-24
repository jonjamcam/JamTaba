# macOS standalone preparation

The [Universal 2 workflow](../../mac/README.md) uses separate native builds,
shared libraries and a requested macOS 12.0 target. The instructions below
describe the alternative manually staged static standalone build.

The proposed static deployment target is macOS 11.0. Set JT_MAC_TARGET consistently
for all three qmake projects if Qt or a dependency needs a newer system.
Use a separate build tree and dependency prefix for each CPU. An Intel
process under Rosetta needs Intel plug-ins. An arm64 process needs arm64
plug-ins. A universal plug-in can serve either if it contains the right slice.

## Before building

Use Xcode and a Qt 5.15 desktop kit for the chosen CPU with Widgets,
Network, Concurrent, WebSockets, Multimedia and MultimediaWidgets.
Use an Apple Silicon compatible Qt 5.15 patch release for arm64. Verify
the Qt architecture and minimum OS independently. For standalone, no external Audio Unit
utility SDK is required. The app uses the system frameworks, the repository's
legacy VST host declarations and its bundled minimp3 source.

Set JAMTABA_MAC_DEPS to an absolute staging prefix with include/ and lib/.
Stage Core Audio PortAudio, Ogg, Vorbis, FFmpeg 4.x with x264, x264 and
miniupnpc. See ../../mac-standalone.pri for archive names. The older
libs/static/mac64 and libs/includes paths remain a fallback.
Run ./check-deps.sh arm64 or ./check-deps.sh x86_64 on the Mac to check
the staged files. This only inspects headers and archive slices. It does
not verify linking, Qt, runtime behavior or distribution rights.

## After compilation is authorized

Use PROJECTS/Jamtaba.pro and the macOS qmake spec. Keep Jamtaba2,
AUScanner and VstScanner together under Jamtaba2.app/Contents/MacOS.
Verify each executable with lipo and otool, deploy Qt frameworks and
plug-ins if using shared Qt, and check for external library references.
Verify the final Info.plist, sign nested code before signing the bundle
and test on a clean Mac. Check licenses, notices and corresponding source
before distribution. Public distribution also needs a signing and
notarization plan.

Test first launch, microphone permission and denial, Core Audio device
changes, Core MIDI, AU and VST scanning, room audio and the audio
preferences in ../BUILD65.md. Confirm the app can reopen after quitting.
