# Looper output checks for standalone and VST3

Start with low monitor levels. The second stereo pair bypasses Master.
In REAPER, expose four track channels and map both stereo output pairs to
separate meters. In standalone, enable four consecutive hardware outputs.
Use a recorded loop, then silence the live input and turn off room audio.

| Looper | Metronome | First pair | Second pair |
| --- | --- | --- | --- |
| 1/2 | 1/2 | Loop and click | Silence |
| 1/2 | 3/4 | Loop | Click |
| 3/4 | 1/2 | Click | Loop |
| 3/4 | 3/4 | Silence | Loop and click |

- Change Master gain. Only the first pair should follow it.
- Switch pairs during playback. Check both stereo channels and listen for duplicates.
- Set two input loopers to different pairs. Check mute, solo, count-in, recording,
  overdub and return to playback. Dry input should stay on Master during playback.
- With a consenting remote tester, verify switching monitor outputs leaves the
  transmitted loop unchanged and never sends the metronome.
- Close and reopen each looper, then restart and check the saved routing.
- With only one stereo output pair presented to the application, verify the loop
  remains audible on it. Restore four outputs and check the saved second pair.
  In REAPER, disconnecting pins alone can leave both plugin buses available.

## Recording after the input fader and pan

Repeat in standalone and VST3 using a fresh profile and a stereo loop.

1. Verify Preferences → Looper → Record after input fader and pan starts unchecked.
   Toggle it and cancel. Reopen preferences and verify it stayed unchecked.
2. Record a centered input with its fader down. Restore the fader and silence
   the source. The pre-fader loop should still play.
3. Enable the checkbox and accept. Record a new layer with the input panned
   hard left, reducing its level halfway through. Restore center and unity.
   Listen to the layer alone. The left pan and level change should remain.
4. Overdub with the input panned right. Verify the old take remains on the
   left and the overdub plays on the right. Check both output pairs.
5. Restart, verify the checkbox stayed selected, then disable it and confirm
   the existing recordings sound unchanged.

## Slot balance

Use a stereo input with different levels on left and right. Set input pan law
to stereo balance, center the input and slot, and set all gains to unity.
Record one layer, silence the input, then compare playback against the live
reference on each output pair. Expect 0 dB difference on each side.
Pan hard left and right and verify the retained side stays at its original
level. Repeat with post-fader capture and check that input pan is applied once.

### Shared pan law in standalone and VST3

Use a quiet stereo signal, unity faders and centered pans. Compare live and
loop playback separately with each law. Original equal power should give
−3.01 dB per side once, compensated and stereo balance should give 0 dB.
Repeat pre- and post-pan, save, reload and check again. Older loops without
capture metadata assume pre-pan. Overdubs keep the first take's capture mode.
Check the click on both output pairs and confirm remote musicians stay unchanged.
