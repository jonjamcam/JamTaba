# VST3 channel identity and Transmit

Use a private room with two audio slots and a second client. Disable video,
configure two inputs named Guitar and Keys with distinguishable signals,
and set both Transmit buttons red before joining. Both strips should appear.
Give each remote strip a different pan and level.

Cycle through the following states, allowing for the NINJAM interval delay.
Repeat in reverse. Both remote strips must remain in order with their
original names and mixer settings, even when both are silent.

| Guitar | Keys | Expected new audio |
| --- | --- | --- |
| Off | Off | Neither |
| On | Off | Guitar on 1 |
| On | On | Guitar on 1, Keys on 2 |
| Off | On | Keys on 2 |
| Off | Off | Neither |

Toggle one input mid-interval. The other must continue without a gap or
a new count-in. Rejoin from the remote client while both sends are off.
Rename a silent input, then explicitly remove and restore channel 2.
Enable the camera and confirm replacement. Check video stays on 2 when
audio 1 is disabled. On a one-channel server, input 2 must never use slot 1.
