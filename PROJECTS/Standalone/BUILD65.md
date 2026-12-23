# JamTaba Revival 65 | Windows x64 standalone test

Extract the package to a new folder. Keep VstScanner.exe beside Jamtaba2.exe.
Back up your standalone settings before testing. Build 65 uses the original
standalone audio and plugin settings. Additional room and directory options
are in the user-scoped JamTaba Revival/Standalone INI file.

## Test checklist

1. In Preferences → Room directory and Listen, turn on Ninbot profile pictures
   and leave Use Cockos only unchecked. Click OK. Hover over a musician’s name on a lobby
   map and check that their picture appears and clears on mouse exit.
   Try a second name and a musician without a picture. The default is off. Reopen the dialog to check
   picture status or retry failed requests.
2. Test Use Cockos only, then return to automatic mode. Automatic mode tries
   Ninbot, Cockos text and Cockos HTML in order. It retains the last good list
   during an outage. Cockos has names but no photos or map positions.
   This fallback is for the directory, not reconnection to a jam.
3. Right-click a room for details, address copying, refresh or Edit Listen URL.
   Test a direct MP3 URL, save, reopen and reset. The probe checks the response
   and content type. Check actual audio with Listen. The local override is
   stored as plain text. Avoid private tokens.
4. In Audio preferences (F5), select Highest for music (~320 kbps stereo at
   44.1/48 kHz, variable rate). Confirm it persists after restart. Normal
   remains the default. Voice chat retains its own lower bitrate.
5. Select a first and last output spanning four channels. In a private room,
   select the second pair in Metronome. Confirm only the click reaches that
   pair and that turning Master down leaves it audible. Switch to the first
   pair and check that Master now controls the click. Stereo devices use
   the main pair only.
6. With another client, test the Room fader, peak indicator and M button.
   Verify local monitoring and outgoing audio stay independent. Check
   Master, Transmit off, separate inputs and clipping indicators.
7. Use the room Looper menu to select an audio input or subchannel. Record,
   play, overdub, clear and save. Check changes to tempo and interval length.
   Test Metronome, Looper and Remember preferences including Cancel, OK,
   disconnect/rejoin and application restart. Check remembered remote levels,
   pan, mute, boost, low cut and collapsed sections.

## Build and verification

The manual windows-vst3.yml workflow on revival-build-64 accepts
standalone=true and a public test_certificate as described in the VST3
build notes. Keep distribute=false. The standalone script runs the
StandaloneMix console tests, builds the scanner and app, checks x64 imports
and tests startup. The hosted runner may show a missing-device warning.
The test closes that dialog before checking the responsive main window.
Synthetic routing tests do not exercise hardware, live streams or room servers.

The build uses the Build 64 static Qt and codec caches plus PortAudio 19.7
(MIT-style license) with ASIO SDK 2.3.4 via vcpkg 2026.07.29. Review the
included notices and Build 64 licensing notes before redistribution. The
release x64 Microsoft Visual C++ runtime is required. This is a private test
build. The existing VST3 binary is unchanged.

## UI follow-up after the Build 65 test package

These changes are source-only pending the next authorized build.

- Check Preferences → Remember → Room directory and Listen in menu order.
  Switch between light and dark themes, then reopen the directory. Turn off
  the country list and confirm that map photos and individual tooltips remain.
  Verify Cancel leaves the setting unchanged and OK persists across restarts.
- Join a room and check that Room sits below Master on the bottom right.
  Check that both faders share a center line and the metronome and master
  groups are vertically centered. Leave and check Master alone is centered.
  Rejoin and collapse and expand the panel. Check for duplicate strips
  or detached peak lights.
- Right-click an input instrument icon or choose Edit instrument name from the
  input menu. Verify the name on a second client and after saving and loading
  a preset. Clearing the name or choosing an icon restores the icon name.
- Drive each input and subchannel separately to 0 dBFS. Check that the
  corresponding peak indicator turns red and clears when clicked.

## Shared VST3 and standalone peak indicators (source only)

For the next authorized builds, check both products. Horizontal faders should
have a vertical 5 × 18 light to the right. Vertical strips should have a
horizontal 18 × 5 light directly above Mute. With the buttons hidden,
the light stays above the meter. Check local inputs in
compact and expanded views, remote channels when changing layout, and the
Master, Room and metronome controls. Drive one channel to 0 dBFS, lower it,
and click the latched red light. Other indicators should retain their state.

### Pending audio preference checks for the next build

- In Audio, verify the device, channel range, sample rate and buffer controls
  alongside Pan law, Meter refresh rate and Encoder quality. Cancel changes
  and reopen. Then accept changes and verify persistence after restart.
- With a quiet stereo signal, compare original (-3 dB center), compensated
  (0 dB center, +3 dB at the extremes) and balance (0 dB center, no boost).
  Check existing and newly added inputs, mono transmission and remote playback.
- Switch from 10 to 60 Hz and check the meters immediately after OK.
  Standalone shares the refresh timer with MIDI and room animations.
- Test Highest (~320 kbps) on a music channel before joining and during a
  session. Listen from a second client. Voice chat uses its own low rate.
