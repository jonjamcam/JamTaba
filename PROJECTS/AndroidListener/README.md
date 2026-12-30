# NINJAM RADIO

Independent native Android listener, source preview. Debug APK built and signature verified. Device validation pending.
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

## Roadmap

| Item | Source status and remaining work |
| --- | --- |
| JTL-001 | Native shell revised. Validate keyboard, rotation and Android 15 insets. |
| JTL-002 | Ninbot radio directory enabled. Cockos directory fallback enabled. Test failures and timeouts on device. |
| JTL-003 | Snapshot occupancy, tempo and names implemented. Continuous updates pending. |
| JTL-004 | Radio preview, receive parser, Android Vorbis decoder and 48 kHz stereo mixer with linear resampling. Direct login, license consent, subscription, live scheduling and output pending. |
| JTL-005 | Foreground radio service and audio focus implemented. Validate screen-off playback, interruptions and notification controls. |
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
