# JamTaba Listener

Independent native Android listener, source preview. Debug APK built and signature verified. Device validation pending.
Android 8 (API 26) is provisional. Test first on Motorola G20 with Android 11.
No microphone, audio upload, VPN, Tor, account or mandatory directory. Uses Android
platform APIs only. No bundled codecs or additional runtime dependencies.

## Using the preview

Save a hostname and port locally, or tap **Refresh directory** for a Ninbot HTTPS
snapshot. Enable Cockos before refreshing to also request its public HTTP text feed.
That request exposes your IP to the directory and its contents can be observed or
altered in transit. Cleartext is restricted to autosong.ninjam.com. Directory
addresses are display and favorite data only. The app never automatically joins them.

Favorites appear first. Removing a favorite leaves a discovered room visible.
Refresh again after rotation or to update names. Counts represent directory entries,
including any listed bots. Ninbot uses roster length when available and Cockos
reports its own count. Advertised capacity may include reserved slots. Ninbot wins
on duplicate addresses. Names are capped at 64 entries and 64 characters each.

**Radio** appears only for matching advertised Ninbot HTTPS streams on ports
2049–2054. Audio is a provider mix with unknown delay. Use **Stop radio** or the
notification to stop. Focus loss and headphone disconnect stop playback. Android
13+ may hide the notification without notification permission. Saved arbitrary
rooms have no direct playback yet.

## Roadmap

| Item | Source status and remaining work |
| --- | --- |
| JTL-001 | Native shell revised. Validate keyboard, rotation and Android 15 insets. |
| JTL-002 | Manual dual-directory discovery implemented. Test failures and timeouts on device. |
| JTL-003 | Snapshot occupancy, tempo and names implemented. Continuous updates pending. |
| JTL-004 | Radio preview, receive parser, Android Vorbis decoder and 48 kHz stereo mixer with linear resampling. Direct login, license consent, subscription, live scheduling and output pending. |
| JTL-005 | Foreground radio service and audio focus implemented. Validate screen-off playback, interruptions and notification controls. |
| JTL-006 | Local favorites and Cockos preference implemented. Verify upgrade from JTL-001. |
| JTL-007 | Public MSG parsing only. Playback-aligned queue and interface pending. |
| JTL-008 | Deferred until a public, optional community source and privacy model are identified. |

## Offline decoder check

In a debug build, tap **Check Vorbis decoder offline**. The app wraps a synthetic
quarter-second impulse train in two NINJAM frames, decodes the complete Ogg
download and checks mono-to-stereo conversion. The check produces no sound and
requires no connection. It does not exercise a live session.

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
