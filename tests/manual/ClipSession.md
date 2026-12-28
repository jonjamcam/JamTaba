# Beta4 recording and chat checks

Use two different names in a private room. Try both directions between
standalone and VST3. Keep a third client connected for chat comparisons.

- [ ] With recording off, join and leave. No session folder should appear.
- [ ] In standalone use Preferences → Recording (F8). In VST3 use the room
      chat … menu. Choose a writable folder, enable recording, then rejoin.
      Check REC appears and each client gets its own directory.
- [ ] Transmit two music channels. Silence both for a complete interval,
      restart one, vote for a tempo change, and leave after playback.
      Check the Ogg files and clipsort.log in Cockos cliplogcvt or REAPER.
      Expect separate local and remote tracks and a gap during silence.
      A partial final interval may be omitted. Check voice and video are absent.
- [ ] Disable recording during a jam. Check the log ends with end. Restart
      recording and confirm the previous files remain unchanged.
- [ ] Right-click a remote name in room chat or on the mixer. Block that
      musician. Their next public and private messages must stay hidden.
      Other messages, room votes, audio, and video should continue.
- [ ] Have the blocked user leave and rejoin under the same name. The block
      should remain until you unblock them or leave the room yourself.
- [ ] Leave and rejoin. Verify both public and private messages are visible.

## Importer regression test

Build tests/recorder/clip_session.cpp with Qt 5.15 Core and src/Common on
the include path. Pass an eight-second Ogg Vorbis file and a fresh output
directory. Run Cockos cliplogcvt on the generated session. Expect four
tracks with positions 0, 0, 16 and 16 seconds. The reader advances by
60 × BPI / BPM per interval line, even when the interval has no clips.

References
- [NINJAM client writer](https://github.com/justinfrankel/ninjam/blob/main/ninjam/njclient.cpp)
- [Cockos cliplogcvt](https://github.com/justinfrankel/ninjam/blob/main/ninjam/cliplogcvt/cliplogcvt.cpp)
