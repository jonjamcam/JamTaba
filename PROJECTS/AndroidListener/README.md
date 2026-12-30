# NINJAM RADIO

Independent native Android listener, source preview. Android 0.1.0 community preview. Headset controls and timer behavior need further device testing.
Android 8 (API 26) is provisional. Test first on Motorola G20 with Android 11.
No microphone, audio upload, VPN, Tor, account or mandatory directory. Uses Android
platform APIs only. No bundled codecs or additional runtime dependencies.

## Using the preview

The app requests a Ninbot HTTPS snapshot once at startup. Tap **Refresh rooms** below the list for later updates. Only rooms advertising
a supported radio stream appear. The app does not probe stream availability.
If Ninbot fails to respond or returns invalid JSON, the app requests Cockos
room metadata over unencrypted HTTP. A valid empty result never triggers fallback.
Cockos names and counts can be modified in transit. The feed cannot set audio URLs.
Existing favorites remain in local storage and are hidden.
Each refresh sorts rooms by listed users, busiest first. Ties keep directory order.
Only rooms with at least one listed user appear. Empty and unknown counts are hidden.
Rotation and returning from the background keep the current snapshot. Counts may include bots.

Tap **Listen** to start a stream. Playback status replaces the room statistics in place. Tap Stop on the same card to end playback. An animated bar shows when the stream is connecting or buffering. Playback uses Ninbot HTTPS streams for ninbot.com ports 2049–2054 and
ninbot.rootsociety.nl port 8001. The primary feed must advertise the matching
ssl_stream. Cockos fallback uses the same fixed HTTPS destinations. Audio is a provider mix with unknown delay. Use **Stop** or the
notification to stop. Focus loss and headphone disconnect stop playback. Android
13+ may hide the notification without notification permission. Saved arbitrary
rooms have no direct playback yet.

## Headset controls

Start a room with **Listen**. When Android routes media buttons to NINJAM RADIO,
a wired headset click or Bluetooth Play/Pause stops the stream. Press again to
reconnect to the same live room. Separate Play, Pause and Stop keys also work.
The app saves only the last successfully started room address for this feature.
A new connection starts a fresh timer session. Unplugging still stops playback.

Android chooses which player receives headset commands. If another player takes
over or Android blocks background restart, select the room in the app again.

## Listening timers

Tap the clock by the title to set either timer to Off, 30 minutes, or 1, 2, 4, 6 or 8 hours.
Save applies changes now and remembers the durations for future sessions.

- Sleep defaults to Off. Its countdown continues across room switches.
- Unattended playback defaults to 6 hours. Switching rooms restarts this limit.
  Five minutes before this limit, expand the silent playback notification for
  **Continue listening** (another full unattended period) or **Stop now**.
- The earlier deadline wins. If sleep is first or tied, playback stops without
  an unattended warning. Continuing never extends the sleep timer.
- Timers start when connecting. Changing a duration restarts that timer only.
  Stopping playback ends the session. A new session starts fresh.

Allow notifications on Android 13+ to see the warning. System notification
settings can hide it. Automatic disconnection still works without permission.

## Roadmap

| Item | Source status and remaining work |
| --- | --- |
| JTL-001 | Native shell revised. Validate keyboard, rotation and Android 15 insets. |
| JTL-002 | Ninbot radio directory enabled. Cockos directory fallback enabled. Test failures and timeouts on device. |
| JTL-003 | Snapshot occupancy, tempo and names implemented. Continuous updates pending. |
| JTL-004 | Radio preview, receive parser, Android Vorbis decoder and 48 kHz stereo mixer with linear resampling. Direct login, license consent, subscription, live scheduling and output pending. |
| JTL-005 | Foreground radio, audio focus and listening timers implemented. Validate screen-off playback, interruptions and notification controls. |
| JTL-006 | Favorite controls removed. Earlier preferences preserved. |
| JTL-007 | Public MSG parsing only. Playback-aligned queue and interface pending. |
| JTL-008 | Deferred until a public, optional community source and privacy model are identified. |

## Validation

Candidate prerequisites are JDK 17, Gradle 8.9 and Android SDK 35.
Only with explicit authorization, run `gradle :app:assembleDebug` here.
The standalone JDK check in `checks/ReceiveChecks.java` belongs in the same
package as IntervalReader and IntervalMixer. Compile those three together only
when authorized and run `org.jamtaba.listener.ReceiveChecks`.
DirectoryChecks additionally needs Directory.java and Android-compatible org.json
on the host classpath. The app uses the system JSON implementation.
See [development log](DEVELOPMENT.md) for evidence and device checks.
Keep commits on jtb_listener with [skip ci]. No automatic builds.
