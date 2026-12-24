# Windows x64 Build 64

The manual [Actions workflow](https://github.com/jonjamcam/JamTaba/actions/workflows/windows-vst3.yml) must run on revival-build-64. The default branch only registers the event. No pushes trigger builds. Leave distribution unchecked for validation. Use a clean Windows 2022 runner with Visual Studio 2022 x64, PowerShell 7.3+, Perl, Git, CMake and an unused C:\jt directory. From the root run ci/qt.ps1 and ci/codecs.ps1 under PROJECTS/Vst3, clone the SDK recursively into C:\jt\sdk as in the workflow, run build-win64.ps1 per README and then ci/audit.ps1.

The scripts target Release static archives with the dynamic MSVC runtime (/MD), matching the existing libcmt exclusion. Install the x64 Visual C++ 2015–2022 redistributable on the host if needed. The workflow checks the binary architecture and imports and records validator output. Cache keys include compiler and Windows SDK versions, bootstrap hashes and a schema version. The summary reports installed bytes. Actions cache storage reports compressed sizes. Hosted images and downloaded build tools can change.

## Sources and redistribution

* [Qt](https://github.com/qt) qtbase, qtwebsockets and qtmultimedia v5.15.2, checked against commit IDs in qt.ps1. Review GPLv3/LGPLv3 and bundled third-party terms. The build uses jom 1.1.3 as a build tool. OpenSSL is disabled. Test secure connections separately.
* [vcpkg 2022.02.23 ports](https://github.com/microsoft/vcpkg/tree/b86c0c35b88e2bf3557ff49dc831689c2f085090/ports) pin Xiph Ogg 1.3.5 and Vorbis 1.3.7 (BSD), miniupnpc 2.1 (BSD), x264 164-5db6aa6cab1b146 (GPL) and FFmpeg 4.4.1 (GPL mode with x264). FFmpeg 5 removed legacy APIs used by the source. Review codec patents and security updates before deployment.
* [StackWalker](https://github.com/JochenKalmbach/StackWalker/tree/7af402408202a5c00021fd57e18e39e7e6f11062) uses BSD terms. The bundled src/Common/minimp3 decoder is LGPL 2.1 or later.
* [Steinberg SDK v3.7.14_build_55](https://github.com/steinbergmedia/vst3sdk/tree/v3.7.14_build_55) offers GPLv3 or proprietary terms. Check this tag's LICENSE.txt.

Public artifacts are distribution. Confirm rights for JamTaba code and assets and GPLv3 compatibility of the complete linked work before enabling upload. Provide the complete corresponding source including exact dependency sources, patches, build scripts and license notices alongside binaries. Meet any applicable LGPL relinking obligations. The workflow collects notices but does not establish rights or host a corresponding-source archive. A successful build alone does not clear distribution.

## REAPER x64 checklist

1. Back up preferences. Remove duplicate builds from the scan path, copy the whole .vst3 bundle to a test path, rescan and load in a blank project. Record OS, REAPER version, commit and scan errors.
2. In a private room with a second client, route two distinct inputs. Check isolation, metronome outputs 3/4, Transmit off at the peer, and transport and tempo changes.
3. Record a known loop, play across interval boundaries, stop and clear. Check timing, clicks, stale audio and editor reopen.
4. Change Metronome, Looper and Remember settings. Check Apply, Cancel, editor reopen, project reload and host restart against expected persistence.
5. Remove and reload the plugin, close the project and quit. Record crashes, hangs, audio dropouts and reproduction steps separately from validator status.

## Verified build record

[Run 51363251019](https://github.com/jonjamcam/JamTaba/actions/runs/51363251019) built commit 9fc895e8 on windows-2022 with MSVC 14.44.35207 and Windows SDK 10.0.26100.0. The Steinberg validator passed 47 tests with zero failures. It reports stereo instead of mono and no 64-bit sample processing. REAPER behavior remains unverified.

The bootstrap uses 2024.11.16 vcpkg tooling with the five older port recipes, hosted MSYS2 utilities and an explicit FFmpeg CMake helper. MSVC x64 uses the portable minimp3 multiply. The UPnP manager no longer includes an unused private header. The final link includes bcrypt for FFmpeg. The import audit found the release VC runtime and no separate Qt or codec DLLs.

The first ten manual jobs used 56 min 15 s from job start to completion, including eight failed attempts. The final cached job took 3 min 38 s. Compressed caches measured 37.87 MiB for Qt and 33.13 MiB for codecs.

For private testing, dispatch via GitHub CLI with distribute=false and test_certificate set to a base64 DER X.509 public encryption certificate. Keep the private key local. Extract test.cms from the encrypted artifact, then use OpenSSL locally.

~~~sh
openssl cms -decrypt -binary -inform DER -in test.cms -inkey recipient.key -out test.zip
~~~

Verify the ZIP hash against the run log before extracting. The private test ZIP from this run has SHA-256 57c41a083672a306b9cda2c67a264d4113e65949421db6d34508c36ea7680e93.

## Pending VST3 voice and video verification for the next build

These changes are source only. Use headphones, a private test room, a second
JamTaba client and consenting participants. Confirm camera permissions and
use a test input before sending anything.

1. In REAPER, route speech to one stereo pair and music to the other.
   Expand the local strips. The mic under each gear selects voice mode for
   that REAPER input. It does not open a separate system microphone.
   Verify that selecting it in the lobby and joining sends no audio.
2. Start Transmit mid-interval on the voice input. Measure first audible
   speech on the second client, then reverse sender and listener. Check
   mono and stereo, 44.1 and 48 kHz, mute, solo, pan, level and receive off.
   Speech uses low-quality Vorbis and incremental playback. Actual delay
   depends on host processing, network, buffering and peer implementation.
3. With both audio sends on, change voice mode on just one input. Its music
   should resume at an interval boundary. Check that the other input never
   drops out. Repeat across a tempo change and after stopping transmission.
4. Open Video in the room. Select an incoming musician without starting a
   camera. Allow for a complete incoming interval and a playback boundary.
   Check a change of musician, a disconnect and a room with no video.
5. Test VST3 to standalone and the reverse on the built-in three-channel
   server. Check JTBv video on channel 2 with one audio channel and on
   channel 3 with two. Standalone counts configured audio groups. VST3
   packs active sends and reserves channel 1 when only video is enabled.
   Add and remove the second send during sharing. Allow an interval for
   video to resume and check both audio sources independently. Stop the
   camera and verify that input settings and voice mode remain intact.
   On a two-channel server, verify that starting video with two sends or
   adding a second send during video is refused without losing a stream.
   Also try joining with the standalone camera already on.
   Repeat with ReaNINJAM listening alongside JamTaba. Use distinct audio
   sources and verify uninterrupted reception of each retained send when
   starting and stopping video. Check that OGGv and JTBv never overlap on
   the same channel and that channel 1 never carries video. Verify that
   removing input 2 ends its audio interval before video moves to channel 2.
6. Test missing, busy and denied cameras. Stop sharing, close the panel,
   leave, reconnect and close the editor. Verify camera release and no
   automatic transmission. Check host CPU, memory, audio continuity and the
   absence of stale video after each transition.
7. Restart with the camera on and off in each client. Standalone restores
   local preview at startup. In VST3, enable the camera beneath the inputs,
   then reopen the REAPER editor and restart REAPER. Check that the same
   device previews in the sidebar. Open Video in a room, verify the sidebar
   releases the device, then close Video and check the sidebar resumes.
   Closing the editor must release the camera without clearing the preference.
   Verify that restored preview sends no JTBv until Share camera is pressed.
   Stop sharing or turn the camera off and restart to verify it stays off.
   Unplug the saved camera and check that another device never starts
   automatically. Check that each client remembers its own choice.
8. In the lobby and again in a room, collapse and expand the input panel
   with one and two strips. Check that each mic stays visible above its meter,
   the panel fits the visible strips after theme changes and editor reopen,
   and toggling one mic leaves the other input and Transmit state unchanged.
9. Set the VST3 looper to ten layers, close it, then reopen it repeatedly.
   Verify the title bar can be dragged and the bottom controls are reachable
   at 1366 × 768 with a visible taskbar. Repeat on a second monitor and at
   increased display scaling. Check that an in-bounds position is preserved.
