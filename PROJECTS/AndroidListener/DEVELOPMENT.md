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

1. Upgrade with saved rooms, test duplicate ports with leading zeros, invalid
   labels, .onion and ports 0 and 65536. Restart offline and remove a favorite.
2. Refresh with Cockos disabled and enabled. Compare names to public listings,
   check partial failures, rotation during refresh and network loss.
3. Start, switch and stop radio. Check notification stop, screen lock, headset
   removal, competing audio, stalled streams and repeated launches on the G20.
4. Check API 26 compatibility, API 33 notification visibility and API 35
   foreground service behavior. Verify no microphone request or room connection.
