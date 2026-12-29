# Jamtaba Classic Mac testing

Please report your Mac model, chip, macOS version, DAW and version, and whether
the DAW is native or running through Rosetta. Back up JamTaba preferences first.
Use a blank project, headphones and a private room for the initial checks.

## Installation

1. Check minimum-os.txt for the reported minimum for your CPU and product.
   Apple Silicon (M1 and later) uses arm64. Intel uses x86_64.
2. For RC1, check the installer with `shasum -a 256 -c SHA256SUMS` in the
   extracted folder. Back up existing Jamtaba2.app and JamTaba.component
   before installing. The package installs all three formats system-wide
   under /Applications and /Library/Audio/Plug-Ins. Remove duplicate user
   copies from scan paths. Skip step 3. The installer is unsigned.
   For loose test bundles, extract with Archive Utility and keep bundles intact.
3. Put Jamtaba2.app in Applications. Put JamTaba.component in
   ~/Library/Audio/Plug-Ins/Components and JamtabaClassic.vst3 in
   ~/Library/Audio/Plug-Ins/VST3. Move older copies outside scan paths.
4. Restart the host and rescan. This is an ad-hoc signed development build.
   If Gatekeeper or a host rejects it, record the exact warning. Do not
   disable system protections. No public signing or notarization is implied.

## Test each format separately

- Standalone: launch twice, select Core Audio input/output, test permission
  prompts, microphone monitoring and playback, then scan AU, VST2 and VST3
  plug-ins. In-process plug-ins must support the running CPU architecture.
- AU: test as a stereo effect in Logic or another AU host. Check pass-through
  before opening the editor, then open the editor, join a room and test send
  and receive. Close/reopen the editor, change buffer size and reload the host.
  This is the legacy AU implementation. Do not assume VST3 feature parity.
- VST3: use REAPER or another VST3 host. Check editor attachment, keyboard
  input and resizing, inputs 1–8, room, looper and click routing across all four stereo pairs,
  transport, project reload, both local mics and the ten-layer looper. Check unsaved loops after reconnecting.
- On a clean profile check the vertical room layout, one looper slot with
  All Layers selected, audio-only mode, chat blocking and multitrack recording.
- Verify audio at 44.1 and 48 kHz. Try a room with another client. Check
  that camera preview requires explicit sharing after restart, that video
  never replaces audio, and that the camera releases when the editor closes.
- On Apple Silicon test native first. If Rosetta is available, repeat in
  Intel mode with a compatible host. Real Intel hardware is a separate test.
  Record crashes, silence, scan failures and steps to reproduce each issue.
