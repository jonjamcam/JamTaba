# JamTaba Video • Windows x64 experiment 01

Requires Windows 10 or 11 x64, .NET Framework 4.8 and Microsoft Edge WebView2 Evergreen Runtime. Extract everything together. This unsigned test application does not install or replace JamTaba.

## One PC, no camera needed

1. Double-click JamTabaVideo.exe. The four faders are dummy controls in a separate host process. They make no sound.
2. Set Tracks to 1 and press Start video. The second process should render an animated 8-second test pattern below B. No camera permission is needed.
3. Wait 15 seconds. Record CPU and private memory from the helper title. Try 2 and 4 tracks. The title sums the helper and its WebView2 environment, including browser processes sharing that profile. CPU is normalized to all logical processors. GPU and host CPU are excluded. Use Task Manager to check GPU Video Decode and the host separately.
4. Resize, minimize, restore, move between screens and change track count. Look for detached, blank, overlapping or frozen tiles. Stop video and check the helper exits. Repeat with REAPER playing to check for audio interruptions. This does not exercise the REAPER plug-in window itself.

## Optional live test on two PCs

Set both benches to 1 track. Tick Second PC (B) only on computer B. Start video on both. Enter the same unique random test phrase (at least 12 characters, ideally 24 random characters) on both helpers. Never use a NINJAM password. Click Share camera on each and confirm. Allow camera access in the VDO.Ninja publisher and complete its camera start prompt. A should see B, and B should see A. Use separate cameras. Close the helper to stop.

Live mode contacts VDO.Ninja and uses WebRTC. A stream ID derived from the phrase and nickname controls discovery. Anyone with the ID may view. This is not authenticated access. VDO.Ninja audio is disabled and microphone permission is denied. If you see a black tile, record which side, whether the publisher preview works and the WebView2 version. The offline clip is bundled locally.

## Native source integration

The accompanying patch targets public JamTaba commit 55b88107. Apply with git apply from the repository root. Build the Windows client separately. Extract the helper files to %LOCALAPPDATA%\JamTabaVideo so JamTabaVideo.exe is directly inside that directory. In the room use vertical tracks, switch off the legacy camera, and click VDO.Ninja. A native child window per remote musician hosts the external view. Stop video or leave the room to exit. Both testers need matching phrases and distinct nicknames. Test with simple ASCII names. The first 12 tiles are supported. Legacy incoming video can still consume resources. For measurements disable traditional cameras on all peers.

Experimental limits include Windows cross-process window parenting, DPI changes, host focus and child window cleanup. The helper uses one WebView2 environment with multiple views. Hardware decode depends on Windows and the graphics driver. There is no interval delay, NINJAMplus negotiation, or automatic mapping of duplicate names.

## Rebuilding

Build JamTabaVideo.cs as a Windows x64 winexe targeting .NET Framework 4.8. Reference System, System.Core, System.Drawing, System.Windows.Forms and Microsoft.Web.WebView2 1.0.2903.40 (net462 Core and WinForms). Include those two WebView2 DLLs, its native x64 WebView2Loader.dll and LICENSE.txt. Copy index.html to media and generate the silent test clip there with

    ffmpeg -f lavfi -i testsrc2=size=320x240:rate=15 -t 8 -c:v libvpx -b:v 250k -an media/test.webm
