# JamTaba public release candidate

Use the same commit on revival-build-64 for all four workflow dispatches.
Check the head SHA of every run before combining artifacts. Keep distribution
off for private test copies. The private Classic fork and experimental video
branch are outside this release.

| Platform input | Standalone input | Expected output |
| --- | --- | --- |
| windows | true | Standalone, VstScanner and Theme Editor |
| windows | false | JamtabaClassic.vst3 and validator log |
| linux | true | x86_64 standalone, VstScanner and Theme Editor |
| macos | true | Universal Jamtaba2.app with both scanners and Theme Editor, AU and VST3 |

The two Unix jobs select products through their platform scripts.
Confirm all three macOS products passed before packaging. The Mac workflow
can retain a partial archive after a failure. The legacy AU is a separate
client and needs its own validation.

## Standalone acceptance

Repeat on Windows, Linux and macOS with clean settings and an upgraded profile.

- [ ] Check the installed app, scanner, theme editor and VST3 interface license.
- [ ] Scan default VST3 folders without adding custom paths. Add a VST2 folder and rescan. Confirm V2 and V3 entries with the same name are selectable.
- [ ] Cancel VST3 discovery and confirm the existing list remains usable. Check a failed plug-in probe does not stop the scan.
- [ ] Test stereo gain, pan, native editor changes, bypass, reorder, removal and state recall after a restart.
- [ ] Verify recording enable and format selection survive restart. Import a clipsort.log session and check interval alignment.
- [ ] Test all available inputs and outputs through 7/8, room output below its fader, independent looper mute, saved loop ending and metronome routing.
- [ ] Check chat blocking clears on rejoin. Check animated map avatars and room previews on name or flag hover only.
- [ ] Open the theme editor, select a setting from the preview, save, restart and check custom overrides.

## Platform and host checks

- [ ] Windows x64 with ASIO, including older VST2 presets and MIDI instruments.
- [ ] Linux x86_64 with Qt xcb, including XWayland. Check editor focus, redraw, resize and reopening.
- [ ] Mac Intel and Apple Silicon with matching native effect architectures. Check AU entries survive a VST rescan, and open an NSView editor.
- [ ] Validate Windows and Mac DAW VST3 builds, then check eight-channel pins, recording, hover and chat in REAPER. Run auval and the separate Mac AU checks in mac/TESTING.md.
- [ ] Install, upgrade and uninstall each package on a clean machine. Preserve existing themes and preferences. Verify final checksums and test ZIP parts under 15 MB.

VST3 effect hosting belongs to standalone. VST3 instruments, sidechain routing,
latency compensation and native Wayland editor embedding remain out of scope.
