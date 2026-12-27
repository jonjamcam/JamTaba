# JamTaba Video • Windows x64 experiment 02

Requires Windows 10 or 11 x64, .NET Framework 4.8 and Microsoft Edge WebView2 Evergreen Runtime. Extract everything together. This unsigned test application does not install or replace JamTaba.

## One PC, no camera needed

1. Double-click JamTabaVideo.exe. The four faders are dummy controls in a separate host process. They make no sound.
2. Set Tracks to 1 and press Start video. The second process should render an animated 8-second test pattern below B. No camera permission is needed.
3. Wait 15 seconds. Record CPU and private memory from the helper title. Try 2 and 4 tracks. The title sums the helper and its WebView2 environment, including browser processes sharing that profile. CPU is normalized to all logical processors. GPU and host CPU are excluded. Use Task Manager to check GPU Video Decode and the host separately.
4. Resize, minimize, restore, move between screens and change track count. Look for detached, blank, overlapping or frozen tiles. Stop video and check the helper exits. Repeat with REAPER playing to check for audio interruptions. This does not exercise the REAPER plug-in window itself.

## Optional live test on two PCs

Set both benches to 1 track. Tick Second PC (B) only on computer B. Start video on both. Enter the same unique random test phrase (at least 12 characters, ideally 24 random characters) on both helpers. Never use a NINJAM password. Click Share camera on each and confirm. Allow camera access in the VDO.Ninja publisher and complete its camera start prompt. A should see B, and B should see A. Use separate cameras. Close the helper to stop.

Live mode contacts VDO.Ninja and uses WebRTC. A stream ID derived from the phrase and nickname controls discovery. Anyone with the ID may view. This is not authenticated access. VDO.Ninja audio is disabled and microphone permission is denied. If you see a black tile, record which side, whether the publisher preview works and the WebView2 version. The offline clip is bundled locally.

## Test 03 • Windows VST3 and one-PC testing

Copy the entire JamTabaRevival.vst3 folder with its Contents/Resources/JamTabaVideo folder intact. Leave the helper in the bundle. Use two distinct nicknames on the same server hostname and port. Publish from Windows Test 02 standalone, then click Receive under the VST3 inputs. The VST3 defaults to receive only to avoid camera contention. Look under the remote musician's fader in REAPER.

To test the local VST3 preview, stop video on standalone first. Stop VST3 video and choose Video settings > Camera + receive. Click Camera and grant permission. The local preview stays below the inputs. Closing the plug-in editor stops video. The helper in this bundle requires the WebView2 runtime. Video is public and live with no musical delay. Changing camera modes requires stopping video. The old Test 02 standalone keeps its floating preview.

## Standalone integration

The helper requires a matching Windows standalone built from experiment/external-video-02. Test 01 and the released JamTaba clients cannot launch this session protocol. Place the entire JamTabaVideo folder alongside Jamtaba2.exe. The experimental packaging script does this automatically.

- [ ] On both PCs join the same public test server using the same hostname and port. Use distinct accounts, vertical mixer strips and two audio channels.
- [ ] Click the camera under local controls, accept the public streaming warning and grant camera permission. No phrase, manual IDs or separate launch are needed. The helper shows the local camera preview.
- [ ] Verify each camera appears below the correct remote musician. Confirm audio stays in JamTaba and both audio channels remain present. Test remote join and departure.
- [ ] Stop with the same button, close the preview, and leave the room in separate runs. Check the camera light and helper processes stop. Joining another room must never start sharing automatically.
- [ ] Disable external video under Preferences > Video and restart to restore traditional video. A previously saved traditional camera selection may reactivate.

The experimental streams are PUBLIC. The server address, port and server-assigned full musician name determine a predictable stream ID. Anyone with that information may derive the link even outside the jam. Do not use for confidential sessions. VDO.Ninja receives the stream ID rather than NINJAM login credentials. IP/hostname aliases or different identities returned by the server can prevent a match. Only use one active publisher per identity.

There is no musical delay or NINJAMplus negotiation yet. Up to 12 vertical remote groups get a WebView, including waiting views for musicians without an active feed. Hardware decode depends on the graphics driver. Measure resource usage again with a real group. Traditional JTBv reception is bypassed in external mode.

## Rebuilding

The Windows standalone build calls build.ps1. For manual builds, build JamTabaVideo.cs as a Windows x64 winexe targeting .NET Framework 4.8. Reference System, System.Core, System.Drawing, System.Windows.Forms and Microsoft.Web.WebView2 1.0.2903.40 (net462 Core and WinForms). Include those two WebView2 DLLs, its native x64 WebView2Loader.dll and LICENSE.txt. Copy index.html to media and generate the silent test clip there with

    ffmpeg -f lavfi -i testsrc2=size=320x240:rate=15 -t 8 -c:v libvpx -b:v 250k -an media/test.webm
