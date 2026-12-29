# Jamtaba Classic

Play live with other musicians on [NINJAM](https://www.cockos.com/ninjam/) servers. Use the standalone app with your audio and MIDI devices, or join from your DAW with the Windows VST3 or macOS Audio Unit plug-in.

**Building from source?** The default branch, `master`, now contains Jamtaba Classic (formerly Revival). [Build Classic on Linux](PROJECTS/Standalone/linux/README.md) or read the [user guide](https://github.com/jonjamcam/JamTaba/wiki). Use `develop` for work in progress. The [pre-Classic snapshot](https://github.com/jonjamcam/JamTaba/tree/pre-classic-master) preserves the previous default branch.

## RC1 preview

The [RC1 test branch](https://github.com/jonjamcam/JamTaba/tree/revival-build-64) includes the following looper changes for standalone and Windows VST3. The beta downloads below predate these changes.

- **Record with the live input muted.** Boost feeds both recording modes. Post includes the input fader and pan by default. Pre skips them. Input mute silences the live path while the looper keeps recording. Turn **Transmit** off to keep playback private.
- **Follow a tempo vote.** Automatic time-stretching is on by default. Amber marks unsaved stretched audio. Use **Save As…** to keep the original. A BPI-only change repeats or shortens the phrase to fit the interval.
- **Soften a click on one layer.** Select ◢ for a 2 ms fade-in, ◣ for a 2 ms fade-out, or both. ↶ clears both fades on that layer. Fades start off and are saved in the loop JSON. The audio files keep their original boundaries.
- **Switch layers on the beat.** Arming another slot keeps a blinking layer mute pending until the interval ends. Previous layers remain audible during count-in and overdubbing unless muted.
- **Keep loops in time.** Standalone converts retained layers when the device sample rate changes. VST3 keeps playing across BPI-only votes.

[Audio signal flow](https://github.com/jonjamcam/JamTaba/wiki/Audio-Signal-Flow) · [Looper walkthrough](https://github.com/jonjamcam/JamTaba/wiki/Looper-and-Monitoring) · [Moving to Classic](https://github.com/jonjamcam/JamTaba/wiki/Revival-Changes)

## Current downloads

These published beta packages predate Classic. Their features and settings folders can differ from a current source build.

**Linux users can now test Beta5 as a single portable AppImage.** It includes Qt and FFmpeg so you can skip the Beta4 installation steps and leave your system libraries alone. Windows and macOS remain on Beta3.

| Platform | Download | Includes |
| --- | --- | --- |
| Linux x86_64 | [Beta5 · AppImage](https://github.com/jonjamcam/JamTaba/releases/download/Beta5/JamTaba2-Beta5-x86_64.AppImage) | Standalone and VST scanner |
| macOS 26 Tahoe or later, Apple Silicon and Intel | [Beta3 · .pkg](https://github.com/jonjamcam/JamTaba/releases/download/Beta3/JamTaba-Mac-Beta-55b88107.pkg) | Standalone and Audio Unit |
| Windows 10/11 x64 | [Beta3 · .exe](https://github.com/jonjamcam/JamTaba/releases/download/Beta3/Jamtaba2-beta-55b88107-x64-Setup.exe) | Standalone, VST scanner and VST3 |

## Run Beta5 on Linux

Download the AppImage above and [SHA256SUMS](https://github.com/jonjamcam/JamTaba/releases/download/Beta5/SHA256SUMS) into the same folder. Open a terminal there and run these commands to verify the file, make it executable and start JamTaba.

```bash
sha256sum -c SHA256SUMS &&
chmod +x JamTaba2-Beta5-x86_64.AppImage &&
./JamTaba2-Beta5-x86_64.AppImage
```

If you see a FUSE error, run the AppImage in extraction mode.

```bash
./JamTaba2-Beta5-x86_64.AppImage --appimage-extract-and-run
```

You don’t need `sudo`, `debtap` or the older Beta4 packages. The Beta4 Debian installer can fail on Linux Mint because it requires older FFmpeg libraries.

[Automated startup tests](https://github.com/jonjamcam/JamTaba/actions/runs/52195746412) opened the main window on Linux Mint 22, Ubuntu 22.04 and 24.04, and Arch Linux using virtual audio and extraction mode. We’d like feedback on real audio interfaces, MIDI, video and live sessions. Please include your distribution and version, device model and any terminal errors, with personal information removed.

## Install Beta3 on macOS or Windows

- **macOS** — Quit JamTaba and your DAW, back up your preferences, then open the Universal 2 installer. The package is unsigned and has not been notarized. If Gatekeeper blocks it, leave security protections enabled and report the exact warning.
- **Windows** — Close JamTaba and your DAW, back up preferences and uninstall any earlier beta. Move manual copies of `JamTabaRevival.vst3` outside your scan folders. Run the installer and select the components you want. The standalone app requires an ASIO driver. Rescan VST3 plug-ins in your DAW after installation.

> **Before joining a room**, check your inputs, Transmit buttons and camera. Transmit defaults to on. Turning on the camera shares video with the room.

## Documentation and source

- [Build Classic on Linux](PROJECTS/Standalone/linux/README.md) · [Standalone plug-in hosting](PROJECTS/Standalone/VST3-HOST.md)
- [Windows VST3](PROJECTS/Vst3/README.md) · [macOS builds](PROJECTS/mac/README.md)
- [User manual](https://github.com/jonjamcam/JamTaba/wiki)
- [Beta5 Linux release notes](https://github.com/jonjamcam/JamTaba/releases/tag/Beta5) and [Beta3 features and installation details](https://github.com/jonjamcam/JamTaba/releases/tag/Beta3)
- [Beta5 source](https://github.com/jonjamcam/JamTaba/tree/Beta5) and [Linux build and packaging workflow](https://github.com/jonjamcam/JamTaba/blob/Beta5/.github/workflows/linux-beta5.yml)
- [Beta3 application source](https://github.com/jonjamcam/JamTaba/tree/55b88107e612dffee9a54288c1af18a9971e8f48)
- [Historical Qt build instructions](https://github.com/jonjamcam/JamTaba/blob/8a3557a84543a480161fbeeb53051917516ea67c/README.md#tools-and-dependencies)

Based on [JamTaba](https://github.com/elieserdejesus/JamTaba) by Elieser de Jesus and contributors.
