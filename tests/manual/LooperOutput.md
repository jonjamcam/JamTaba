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

1. Verify Preferences → Looper → Record after input fader and pan starts checked.
   Toggle it and cancel. Reopen preferences and verify it stayed checked.
   Disable it and accept to test pre-fader capture.
2. Record a centered input with its fader down. Restore the fader and silence
   the source. The pre-fader loop should still play.
3. Enable the checkbox and accept. Record a new layer with the input panned
   hard left, reducing its level halfway through. Restore center and unity.
   Listen to the layer alone. The left pan and level change should remain.
4. Overdub with the input panned right. Verify the old take remains on the
   left and the overdub plays on the right. Check both output pairs.
5. Restart, verify the checkbox stayed selected, then disable it and confirm
   the existing recordings sound unchanged.

## Recording with the live input muted

Repeat for each tap, with a quiet input and a consenting remote listener.

1. Record a reference loop at unity, lock it, and arm a second slot.
2. Mute the input and record a different phrase. During count-in and recording,
   both listeners should hear only the reference. At playback the new phrase
   should join it while the live input stays muted.
3. Repeat with +6 dB boost. Both taps should capture the boost exactly once.
   Only the post-fader take should follow changes in input fader and pan.
4. Overdub with input mute engaged. Listen for the previous layer during
   recording and the added phrase on the following pass.
5. Mute the looper too. Both listeners should hear silence while recording.
   Unmute only the looper and check that the new take was captured.
6. Repeat on an auxiliary output. Check that no muted live signal reaches
   the main output, auxiliary pair or room send.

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

### Looper master M and S

Use two distinct live inputs and a recognizable loop. Test both output pairs
with a second client listening after the NINJAM interval delay.

- M on the looper silences playback locally and remotely. Live audio continues.
  Record while muted, then unmute mid-cycle and verify position and content.
- S on the looper isolates it on its selected pair. The other pair, click, room
  and dry monitor should be silent. Both sends should sound unchanged.
- S on input 2 should isolate its input and loop locally. Verify that input 1,
  including any MIDI instrument, continues to reach the second client.
- Solo a loop and an input together. Loop solo takes priority. Stop the loop
  and confirm that input solo resumes. M wins over S on the same source.
- With Transmit on, check the following combinations locally and remotely.
  Repeat with loop outputs 1/2 and 3/4, both pre- and post-fader recording,
  and a muted subchannel alongside an unmuted sibling. During count-in and
  overdub, confirm a muted mic cannot enter the loop. Unmute mid-cycle and
  verify the existing loop stayed in sync.

  | Input M | Looper M | Expected during playback |
  | --- | --- | --- |
  | Off | Off | Live and loop |
  | On | Off | Loop only |
  | Off | On | Live only |
  | On | On | Silence |

- Disable Transmit on one input. Its local monitor should continue while
  its room send stops. Check the other input is unaffected.

## VST3 saved loop tail regression

Use a 44,100 Hz REAPER project and a 120 BPM, 16 BPI room. Open a saved
three-layer loop with audio through its last beat. Mute the live input,
leave the looper unmuted, and play at least three complete intervals.
Hover over the saved loop name. Expect 352,800 rendered frames per interval.
Note the trailing zero count before routing (intentional rests also count).
Check the final beat on 1/2 and 3/4 separately, then with looper solo.
Repeat after closing and reopening the editor. Verify that switching outputs
never doubles playback and that loop mute leaves unmuted live audio audible.

## VST3 room reconnect

1. In one plug-in instance, record different unsaved loops on both channels.
   Set different layer levels and output pairs. Leave while playing.
2. Rejoin without unloading the plug-in. Verify that neither loop plays or
   transmits automatically. Open both loopers and check the waveforms,
   levels and routing. Press Play and listen through the last beat.
3. Repeat with a different room tempo. Check the beat display against the
   new room. Clear one layer explicitly and verify it stays cleared on rejoin.
