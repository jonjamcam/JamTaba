**Community test build.** [RC2 remains the recommended release](https://github.com/jonjamcam/JamTaba/releases/tag/RC2). Back up your settings, projects and plug-ins before testing. RC3 uses the same Classic settings and plug-in IDs, so avoid installing duplicate copies. Close JamTaba and your DAW before installing.

### What to test

- Join a jam, then open **View → VDO.Ninja phone QR** in standalone or **VDO QR** in the VST3 room. Check the room name before scanning or enter it manually. Allow camera access only. VDO.Ninja is a separate service and your jam password does not protect the video room. Timing exchange is optional.
- Try the native Linux VST3 in a blank project. Check audio, resize and reopen the editor, and start and stop playback.
- Check microphone, Transmit and camera settings before joining. Use headphones and a private room for your first test.

### Choose your download

**Windows x64** — Run `Jamtaba-Classic-RC3-x64-Setup.exe`. Uninstall the previous Classic version first. Choose standalone, VST3 or both. The standalone app requires ASIO and the installer may prompt for the [Microsoft Visual C++ x64 runtime](https://aka.ms/vs/17/release/vc_redist.x64.exe). The Windows test runner displayed a “Fatal error!” dialog at startup. The main window responded after dismissal. Please report the exact message if you see it with your audio device connected.

**macOS 26+ Universal** — `Jamtaba-Classic-RC3-Universal.pkg` installs the standalone app, Audio Unit and VST3 for Intel and Apple Silicon. Back up existing copies first, then rescan plug-ins in your DAW.

**Linux x86_64 standalone** — Download `JamTaba2-RC3-x86_64.AppImage`. Mark it executable and launch it.

```sh
chmod +x JamTaba2-RC3-x86_64.AppImage
./JamTaba2-RC3-x86_64.AppImage
```

If FUSE is unavailable, add `--appimage-extract-and-run` to the launch command.

**Linux with optional VST3** — Choose the `.tar.gz` for Debian 13 or Ubuntu 22.04. Extract the archive, open a terminal inside its folder and run `bash install.sh --vst3` for both components or `bash install.sh` for standalone only. No sudo required. Move older copies out of your scan path first. Rescan `~/.vst3` in your DAW. The editor requires X11 or XWayland and a compatible VST3 host run loop. Real DAW testing is pending.

The Windows and Mac installers are unsigned. The Mac package is not notarized. Verify your download against `RC3-SHA256SUMS.txt` and report security warnings without disabling system protections.

[Report problems](https://github.com/jonjamcam/JamTaba/issues) with your OS version, audio interface, DAW, plug-in format, and steps to reproduce. Leave private room links and QR codes out of screenshots.
