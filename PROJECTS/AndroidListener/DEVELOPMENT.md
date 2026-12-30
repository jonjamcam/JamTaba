# Listener development log

## JTL-001 baseline

Reviewed README, build configuration, manifest and activity at
2262794f26153c666317e1caf81539b6df8f65b8. The activity combined raw JSON,
validation and rendering. Room controls could crowd out the list on small screens.

## Discovery and receive-only preview

- Moved normalization and network parsing into Directory. Retained the activity's
  rooms preference key, canonicalized ports and deduplicated saved addresses.
  A single scroll container keeps all controls reachable. Network work runs off
  the UI thread. Responses have byte, time and room limits.
- Public GET checks found JSON at https://ninbot.com/app/servers.php and SERVER
  text at http://autosong.ninjam.com/serverlist.php. The HTTPS equivalent and
  HTTPS server-list.php returned 404. One sample included 14 standard records
  plus a lobby, deliberately excluded. No HTML scraping or silent HTTP fallback.
- Six Ninbot entries advertised https://ninbot.com/radio/{port}. RadioService
  constructs only those fixed URLs and never opens a NINJAM connection. This
  avoids a separate musician login per app listener. Provider-side relay slots
  and direct zero-channel client accounting remain unverified. Do not assume
  a direct login is exempt. Confirm with public documentation or a consenting
  operator before a direct connection test. No room login or audio fetch performed.
- Used public desktop client message definitions as a wire-format reference.
  IntervalReader handles post-login frames only, grouping OGGv chunks by GUID.
  Its output is compressed data. IntervalMixer expects already aligned PCM16
  at one rate and carries fractional frame duration between intervals. Neither
  is connected to RadioService. Next evaluate Android MediaExtractor/MediaCodec
  with complete locally generated Vorbis fixtures. Bound decoded memory, expire
  incomplete downloads and test late, silent and missing intervals before live use.
  Public chat needs the same playback clock. Radio delay is unknown.
- Synthetic checks cover tempo, interleaved GUIDs, public messages, short chunks
  and stereo mixing. No compilation, Java execution, CI or device tests performed.

## First authorized device pass

1. Upgrade over the previous debug APK. Check that saved addresses and favorite
   controls stay hidden.
2. Refresh and verify each listed room has a Radio button. Test rotation and
   network loss.
3. Start, switch and stop radio. Check notification stop, screen lock, headset
   removal, competing audio, stalled streams and repeated launches on the G20.
4. Check API 26 compatibility, API 33 notification visibility and API 35
   foreground service behavior. Verify no microphone request or room connection.

## JTL-004 local compilation and offline decoder

After compilation authorization, built a debug APK directly with the JDK 21
compiler targeting Java 17, Android 35 platform, AAPT2, D8, zipalign and
apksigner from Build Tools 35. Gradle was unavailable. Packaging supplied the
application ID and version from app/build.gradle. Verified APK signatures v2/v3,
minimum API 26, target 35, permissions and presence of the debug asset.
The temporary debug key is local to this environment. No CI or device run.

ReceiveChecks and DirectoryChecks passed on the host. DirectoryChecks used
com.vaadin.external.google:android-json:0.0.20131108.vaadin1 only on the test
classpath. Coverage includes directory roster parsing, stream allowlisting,
interleaved frames, malformed chunks, fractional frame totals and block offsets.

VorbisDecoder uses MediaExtractor and MediaCodec on complete in-memory Ogg
downloads. Limits per call are 2 MiB encoded and 8 MiB PCM16 payload, with a
10-second drain loop budget. Native calls can still block. The mixer now converts
mono or stereo inputs to 48 kHz using linear interpolation. Before live use,
budget memory across all channels, handle late packets, test high-rate aliasing,
and schedule against a shared AudioTrack playback clock.

The debug check uses a generated 44.1 kHz mono impulse train. Recreate it with
`ffmpeg -f lavfi -i "aevalsrc=0.4*eq(mod(n\,1000)\,0):s=44100:d=0.25" -c:a libvorbis check.ogg`.
Run the offline check on the G20 before the radio tests above. Android codec
behavior, actual audio output and the Gradle build remain unverified.

## Stream-only directory

Removed favorite controls and manual address entry without clearing preferences.
Skipped Cockos requests because the text records lack stream URLs. Filtered
Ninbot rows and counts by the advertised HTTPS allowlist. DirectoryChecks now
covers missing and mismatched URLs and an empty playable set. Both host suites
passed and the rebuilt APK signature verified. Device validation remains pending.

## Occupancy order

Each refresh ranks supported streams by displayed occupancy. A host regression check covers numeric order, ties, empty rooms and unknown counts.

## Startup refresh

Fetch once on launch. Retain the pending or completed request across configuration
changes, including failures. Further requests require **Refresh directory**.
On device, rotate while loading, background and resume, and check that starting
offline waits for a manual retry after connectivity returns.

## NINJAM RADIO

The launcher, screen and notification share the app label. Kept the application ID for updates. Filter out empty and unknown occupancy before sorting supported streams. Counts are directory snapshots and may include bots.

## Room list controls

Moved Refresh rooms below the list, including when the list is empty. Moved the offline decoder diagnostic and fixture to checks/android outside the APK. Startup refresh remains unchanged.

## HTTPS radio and directory fallback

Verified seven public Ninbot ssl_stream mappings, including the Root Society relay
at https://ninbot.rootsociety.nl/live. Cockos HTTPS serverlist.php returned 404.
Only directory failures trigger an HTTP metadata lookup. Ignore the resident
ninbot_ entry in Cockos counts. No fallback to HTTP audio or direct room login.
Host checks passed for fallback, empty primary results, ordering and filtering.
Signed APK verified. Live playback and device failover remain untested.

## Playback feedback and room layout

A fixed player shows the active room, Stop control and indeterminate progress
during preparation and MediaPlayer buffering events. The foreground notification
mirrors these states. A visible activity subscribes to the current service state.
The list separates room metadata from names and marks the selected stream.
PlaybackChecks exercises loading, interruption, observer reattachment and stop.
On the G20 verify rotation, slow connections, stream switching, headset removal,
notification stop and large fonts. Live stream duration is unknown.

## Inline player

The selected card swaps its stats for playback feedback in a reserved space. Listen becomes Stop in place. A separate Stop control appears below the list only when a refresh omits the active room. Verify switching between distant rooms while scrolled on the G20.

## JTL-005 unattended playback

Implemented two monotonic deadlines in RadioService. Handler callbacks use the
existing MediaPlayer partial wake lock during playback. No polling, exact alarm
permission, sensors or screen wake. Stop releases MediaPlayer and audio focus.
Preferences store durations only. TimerChecks simulates warning, expiry,
extension, stale notification actions, disabled limits and room changes.

Pending device checks: set protection to 30 minutes, lock the screen, inspect the
silent countdown after 25 minutes, extend and then test expiry in another session.
Check sleep across room switches, Android 13 notification denial, and Motorola
battery management. System suspension can delay callbacks.

## Launcher icon

Added a text-free teal vector sphere and white play symbol for adaptive Android launchers. Verified the signed APK references the adaptive icon. Launcher masks vary by device.

Launcher background changed to pure black (#000000).

Converted the foreground sphere and play symbol shading to grayscale as well.

## Hardware playback controls and monochrome theme

Added a platform MediaSession and explicit media button receiver for restart.
Only reconnect to a saved room after checking the fixed HTTPS allowlist.
No Bluetooth discovery or pairing permissions. Main UI now uses pure black,
charcoal cards and white controls. MediaKeyChecks compiles with MediaKey.java
against API 35 android.jar and runs on the host JVM using inlined key constants.

Pending Motorola tests: start each of two rooms in turn, lock the screen, stop
and resume the second with wired and Bluetooth controls. Check an unplug,
a competing media app, and a Play press after the service has exited.

## 0.1.0 Android community preview

Version code 2. Non-debuggable package signed with the existing local test
certificate for continuity with earlier APKs. Test distribution only. The
signing key is outside the repository. No production signing configuration.
