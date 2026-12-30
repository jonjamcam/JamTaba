# JamTaba Listener
Independent public Android receive-only NINJAM client. Initial source scaffold, not a working audio listener yet.

## Build prerequisites (candidate, untested)
JDK 17, Gradle 8.9, Android SDK 35. From this directory run `gradle :app:assembleDebug` only when authorized. No automated workflow is included.

## Roadmap
- JTL-001: native Android shell and saved room addresses (initial implementation).
- JTL-002: verify public directory formats and implement discovery.
- JTL-003: occupancy and musician names.
- JTL-004: receive-only NINJAM protocol, interval synchronization, Ogg Vorbis decoding and stereo mixing. Verify authentication and server slot behavior before deployment.
- JTL-005: background playback and audio focus.
- JTL-006: favorites and preferences.
- JTL-007: room chat.
- JTL-008: community chat research.

No microphone, audio transmission, or VPN dependencies. Android 8+ provisional; first device test Android 11. Keep desktop projects unchanged. Build and runtime validation pending.
