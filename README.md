# Jamtaba Classic

Play live with other musicians on [NINJAM](https://www.cockos.com/ninjam/) servers. Use the standalone app with your audio and MIDI devices, or join from your DAW with VST3 on Windows, Linux and macOS or Audio Unit on macOS.

## RC4 development

This branch combines the RC3 phone video and Linux plug-in work with fixes for fragmented NINJAM messages, room cleanup, rapid room switches and receive-rate reporting. See the [RC4 test checklist](RC4.md). No RC4 binaries have been published from this branch.

Join a jam and choose **View → VDO.Ninja phone QR** (Ctrl+Shift+6) in standalone or **VDO QR** in the VST3 room. Confirm the video room or enter it manually, then scan with your phone. Allow camera access only. VDO.Ninja is a separate service and the jam password does not protect the video room. Timing exchange is optional. Refresh and rescan after changing delay.

The [Linux VST3](PROJECTS/Vst3/Linux.md) is a separate bundle from the AppImage. The downloads below are still RC2.

## Download Jamtaba Classic RC2

[Release notes](https://github.com/jonjamcam/JamTaba/releases/tag/RC2) · [User manual](https://github.com/jonjamcam/JamTaba/wiki) · [SHA-256 checksums](https://github.com/jonjamcam/JamTaba/releases/download/RC2/RC2-SHA256SUMS.txt)

All three packages use the same [RC2 source revision](https://github.com/jonjamcam/JamTaba/tree/RC2). This release candidate fixes mixer strips that could remain after a player left and replaces missing looper fade and undo symbols with drawn icons. The macOS installer now includes VST3.

| Platform | Download | Includes |
| --- | --- | --- |
| Windows 10/11 x64 | [Windows installer](https://github.com/jonjamcam/JamTaba/releases/download/RC2/Jamtaba-Classic-RC2-x64-Setup.exe) | Standalone, VST scanner and VST3 |
| Linux x86_64 | [AppImage](https://github.com/jonjamcam/JamTaba/releases/download/RC2/JamTaba2-RC2-x86_64.AppImage) | Standalone and VST scanner |
| macOS 26 Tahoe or later, Apple Silicon and Intel | [Universal installer](https://github.com/jonjamcam/JamTaba/releases/download/RC2/Jamtaba-Classic-RC2-Universal.pkg) | Standalone, Audio Unit and VST3 |

Back up your projects, loops and preferences before upgrading. Compare your download’s SHA-256 with the matching entry in the checksum file. Close Jamtaba and your DAW before installing.

### Windows

Run the unsigned installer and select standalone, VST3 or both. Standalone requires an **ASIO driver**. If upgrading, uninstall the previous Classic or Revival build first. Move any manually installed copies of `JamTabaRevival.vst3` and `JamtabaClassic.vst3` outside your DAW’s scan folders. Both editions share a plug-in ID. Rescan after installation.

### Linux

Save the AppImage and checksum file in the same directory. From that directory, run

```bash
grep '  JamTaba2-RC2-x86_64.AppImage$' RC2-SHA256SUMS.txt | sha256sum -c - &&
chmod +x JamTaba2-RC2-x86_64.AppImage &&
./JamTaba2-RC2-x86_64.AppImage
```

If FUSE is unavailable, run `./JamTaba2-RC2-x86_64.AppImage --appimage-extract-and-run`. The AppImage runs without installation and does not include a DAW plug-in.

### macOS

Open the Universal package, then rescan Audio Units and VST3 plug-ins in your DAW. The installer is unsigned and has not been notarized. If Gatekeeper blocks it, leave security protections enabled and report the exact warning.

> **Before joining a room**, check your inputs, Transmit buttons and camera. Transmit defaults to on. Turning on the camera shares video with the room.

## Testing and feedback

Windows standalone and VST3 have been tested with RC2. Linux passed automated startup checks on Debian 13, Mint 22, Ubuntu 22.04 and 24.04, and Arch Linux. We welcome live-session reports, especially for Linux MIDI devices and macOS plug-in scanning.

[Report an issue](https://github.com/jonjamcam/JamTaba/issues) with your OS version, audio device, sample rate, app or plug-in format, DAW if applicable, and steps to reproduce. For Linux MIDI startup problems, see [issue #7](https://github.com/jonjamcam/JamTaba/issues/7).

## Using the looper

- **Record with the live input muted.** Boost feeds both recording modes. Post includes the input fader and pan by default. Pre skips them. Input mute silences the live path while the looper keeps recording. Turn **Transmit** off to keep playback private.
- **Follow a tempo vote.** Automatic time-stretching is on by default. Amber marks unsaved stretched audio. Use **Save As…** to keep the original. A BPI-only change repeats or shortens the phrase to fit the interval.
- **Soften a click on one layer.** Select ◢ for a 2 ms fade-in, ◣ for a 2 ms fade-out, or both. ↶ clears both fades on that layer. Fades start off and are saved in the loop JSON. The audio files keep their original boundaries.
- **Switch layers on the beat.** Arming another slot keeps a blinking layer mute pending until the interval ends. Previous layers remain audible during count-in and overdubbing unless muted.
- **Keep loops in time.** Standalone converts retained layers when the device sample rate changes.

[Audio signal flow](https://github.com/jonjamcam/JamTaba/wiki/Audio-Signal-Flow) · [Looper walkthrough](https://github.com/jonjamcam/JamTaba/wiki/Looper-and-Monitoring) · [Moving to Classic](https://github.com/jonjamcam/JamTaba/wiki/Revival-Changes)

## Documentation and source

- [Build Classic on Linux](PROJECTS/Standalone/linux/README.md) · [Standalone plug-in hosting](PROJECTS/Standalone/VST3-HOST.md)
- [Linux VST3](PROJECTS/Vst3/Linux.md) · [Windows VST3](PROJECTS/Vst3/README.md) · [macOS builds](PROJECTS/mac/README.md)
- [User manual](https://github.com/jonjamcam/JamTaba/wiki)
- [RC2 source](https://github.com/jonjamcam/JamTaba/tree/RC2) · [Build records](https://github.com/jonjamcam/JamTaba/releases/download/RC2/RC2-builds.txt) · [Windows installer source](https://github.com/jonjamcam/JamTaba/releases/download/RC2/RC2-Windows-Installer-Source.zip)
- [Pre-Classic snapshot](https://github.com/jonjamcam/JamTaba/tree/pre-classic-master)
- [Historical Qt build instructions](https://github.com/jonjamcam/JamTaba/blob/8a3557a84543a480161fbeeb53051917516ea67c/README.md#tools-and-dependencies)

Based on [JamTaba](https://github.com/elieserdejesus/JamTaba) by Elieser de Jesus and contributors.
