# JamTaba 2

Play live with other musicians on [NINJAM](https://www.cockos.com/ninjam/) servers. Use the standalone app with your audio and MIDI devices, or join from your DAW with the Windows VST3 or macOS Audio Unit plug-in.

## Current downloads

> [!WARNING]
> **Linux Beta4 has known installation problems.** We recommend waiting for the next Linux build unless you’re helping test the installers.
>
> Installation failed on Linux Mint because the required FFmpeg 4 libraries were unavailable. If you see dependency errors, stop the installation. Do not downgrade system libraries or force package installation.

Windows and macOS users can continue using Beta3.

| Platform | Installer | Includes |
| --- | --- | --- |
| Arch Linux x86_64 | [Beta4 · testing only · .pkg.tar.zst](https://github.com/jonjamcam/JamTaba/releases/download/Beta4/jamtaba2-beta-bin-4.55b88107-1-x86_64.pkg.tar.zst) | Standalone and VST scanner |
| Ubuntu 22.04 amd64 | [Beta4 · testing only · .deb](https://github.com/jonjamcam/JamTaba/releases/download/Beta4/jamtaba2-beta4-amd64.deb) | Standalone and VST scanner |
| macOS 26 Tahoe or later, Apple Silicon and Intel | [Beta3 · .pkg](https://github.com/jonjamcam/JamTaba/releases/download/Beta3/JamTaba-Mac-Beta-55b88107.pkg) | Standalone and Audio Unit |
| Windows 10/11 x64 | [Beta3 · .exe](https://github.com/jonjamcam/JamTaba/releases/download/Beta3/Jamtaba2-beta-55b88107-x64-Setup.exe) | Standalone, VST scanner and VST3 |

## Linux Beta4 installation for testers

Download the package for your distribution above. Open a terminal in the folder where you saved it. To verify the download, save [SHA256SUMS](https://github.com/jonjamcam/JamTaba/releases/download/Beta4/SHA256SUMS) in the same folder and run `sha256sum --check --ignore-missing SHA256SUMS`. Check that your installer is listed as `OK` before continuing.

### Arch Linux

Use the native package directly. No conversion with `debtap` is needed.

```bash
sudo pacman -U ./jamtaba2-beta-bin-4.55b88107-1-x86_64.pkg.tar.zst
```

**Cancel if Pacman asks to remove `gcc-libs`.** Check that you selected the Beta4 file above. Avoid forcing file overwrites. Beta4 keeps its compatible Qt WebSockets and MiniUPnPc libraries in JamTaba’s own directory.

### Ubuntu 22.04

```bash
sudo apt install ./jamtaba2-beta4-amd64.deb
```

This build requires FFmpeg 4 libraries. Compatibility with other Ubuntu releases and Debian-based distributions is unconfirmed.

### Test the installation

Open **Jamtaba2 beta** from the applications menu. If it fails to start, run `/opt/jamtaba2-beta/Jamtaba2` in a terminal to see diagnostic messages.

Both packages passed automated installation and shared library checks. We’re looking for reports from real audio setups. Please include your distribution and version, installer filename, audio interface, and the first step that failed. Copy the exact error message and remove any personal information before sharing.

## Install Beta3 on macOS or Windows

- **macOS** — Quit JamTaba and your DAW, back up your preferences, then open the Universal 2 installer. The package is unsigned and has not been notarized. If Gatekeeper blocks it, leave security protections enabled and report the exact warning.
- **Windows** — Close JamTaba and your DAW, back up preferences and uninstall any earlier beta. Move manual copies of `JamTabaRevival.vst3` outside your scan folders. Run the installer and select the components you want. The standalone app requires an ASIO driver. Rescan VST3 plug-ins in your DAW after installation.

> **Before joining a room**, check your inputs, Transmit buttons and camera. Transmit defaults to on. Turning on the camera shares video with the room.

## Documentation and source

- [User manual](https://github.com/elieserdejesus/JamTaba/wiki)
- [Beta4 Linux release notes](https://github.com/jonjamcam/JamTaba/releases/tag/Beta4) and [Beta3 features and installation details](https://github.com/jonjamcam/JamTaba/releases/tag/Beta3)
- [Beta4 source](https://github.com/jonjamcam/JamTaba/tree/Beta4) and [Linux build and packaging workflow](https://github.com/jonjamcam/JamTaba/blob/Beta4/.github/workflows/linux-beta4.yml)
- [Beta3 application source](https://github.com/jonjamcam/JamTaba/tree/55b88107e612dffee9a54288c1af18a9971e8f48)
- [Legacy Qt build instructions for the master branch](https://github.com/jonjamcam/JamTaba/blob/8a3557a84543a480161fbeeb53051917516ea67c/README.md#tools-and-dependencies)
