# Jamtaba Classic

Play live with other musicians on [NINJAM](https://www.cockos.com/ninjam/) servers. Use the standalone app with your audio and MIDI devices, or join from your DAW with the Windows VST3 or macOS Audio Unit plug-in.

**Building from source?** The default branch, `master`, now contains Jamtaba Classic (formerly Revival). [Build Classic on Linux](PROJECTS/Standalone/linux/README.md) or read the [user guide](https://github.com/jonjamcam/JamTaba/wiki). Use `develop` for work in progress. The [pre-Classic snapshot](https://github.com/jonjamcam/JamTaba/tree/pre-classic-master) preserves the previous default branch.

## Current downloads

**Linux RC1** is a Jamtaba Classic release candidate for testing the [MIDI startup crash fix](https://github.com/jonjamcam/JamTaba/issues/7). Please try several launches with your MIDI devices connected, then change MIDI selections and check notes, clock and audio. The Linux download includes the standalone application and scanner. It does not include a DAW plug-in.

Windows and macOS remain on Beta3. Those packages predate Classic and may use different settings folders.

| Platform | Download | Includes |
| --- | --- | --- |
| Linux x86_64 | [RC1 · AppImage](https://github.com/jonjamcam/JamTaba/releases/download/RC1/JamTaba2-RC1-x86_64.AppImage) | Standalone and VST scanner |
| macOS 26 Tahoe or later, Apple Silicon and Intel | [Beta3 · .pkg](https://github.com/jonjamcam/JamTaba/releases/download/Beta3/JamTaba-Mac-Beta-55b88107.pkg) | Standalone and Audio Unit |
| Windows 10/11 x64 | [Beta3 · .exe](https://github.com/jonjamcam/JamTaba/releases/download/Beta3/Jamtaba2-beta-55b88107-x64-Setup.exe) | Standalone, VST scanner and VST3 |

## Run RC1 on Linux

Download the AppImage above and [SHA256SUMS](https://github.com/jonjamcam/JamTaba/releases/download/RC1/SHA256SUMS) into the same folder. Open a terminal there and run these commands to verify the file, make it executable and start JamTaba.

```bash
sha256sum -c SHA256SUMS &&
chmod +x JamTaba2-RC1-x86_64.AppImage &&
./JamTaba2-RC1-x86_64.AppImage
```

If you see a FUSE error, run the AppImage in extraction mode.

```bash
./JamTaba2-RC1-x86_64.AppImage --appimage-extract-and-run
```

You don’t need `sudo`, `debtap` or the older Beta4 packages. The Beta4 Debian installer can fail on Linux Mint because it requires older FFmpeg libraries.

[Automated startup tests](https://github.com/jonjamcam/JamTaba/actions/runs/52569629423) opened the main window on Debian 13, Linux Mint 22, Ubuntu 22.04 and 24.04, and Arch Linux using virtual audio and extraction mode. We’d like feedback on real audio interfaces, MIDI, video and live sessions. Please include your distribution and version, device model and any terminal errors, with personal information removed.

## Install Beta3 on macOS or Windows

- **macOS** — Quit JamTaba and your DAW, back up your preferences, then open the Universal 2 installer. The package is unsigned and has not been notarized. If Gatekeeper blocks it, leave security protections enabled and report the exact warning.
- **Windows** — Close JamTaba and your DAW, back up preferences and uninstall any earlier beta. Move manual copies of `JamTabaRevival.vst3` outside your scan folders. Run the installer and select the components you want. The standalone app requires an ASIO driver. Rescan VST3 plug-ins in your DAW after installation.

> **Before joining a room**, check your inputs, Transmit buttons and camera. Transmit defaults to on. Turning on the camera shares video with the room.

## Documentation and source

- [Build Classic on Linux](PROJECTS/Standalone/linux/README.md) · [Standalone plug-in hosting](PROJECTS/Standalone/VST3-HOST.md)
- [Windows VST3](PROJECTS/Vst3/README.md) · [macOS builds](PROJECTS/mac/README.md)
- [User manual](https://github.com/jonjamcam/JamTaba/wiki)
- [RC1 Linux release notes](https://github.com/jonjamcam/JamTaba/releases/tag/RC1) and [Beta3 features and installation details](https://github.com/jonjamcam/JamTaba/releases/tag/Beta3)
- [RC1 source](https://github.com/jonjamcam/JamTaba/tree/RC1) and [Linux build and packaging workflow](https://github.com/jonjamcam/JamTaba/blob/RC1/.github/workflows/linux-rc1.yml)
- [Beta3 application source](https://github.com/jonjamcam/JamTaba/tree/55b88107e612dffee9a54288c1af18a9971e8f48)
- [Historical Qt build instructions](https://github.com/jonjamcam/JamTaba/blob/8a3557a84543a480161fbeeb53051917516ea67c/README.md#tools-and-dependencies)

Based on [JamTaba](https://github.com/elieserdejesus/JamTaba) by Elieser de Jesus and contributors.
