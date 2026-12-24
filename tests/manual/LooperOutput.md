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
