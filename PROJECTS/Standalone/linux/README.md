# Build Jamtaba Classic on Linux

The automated build uses Ubuntu 22.04 x86-64, Qt 5.15 and system audio and video libraries. It builds the standalone app, VST scanner and theme editor. The scanner lets standalone host plug-ins. This build does not produce a Linux DAW plug-in.

## Clean build from master

Use a fresh checkout. If you have a local branch with changes, clone into a different folder. The [build script](../build-unix.sh) uses sudo for APT dependencies and fetches the [pinned VST3 interfaces](../host-sdk.sh) from GitHub. Run the build as your normal user.

```bash
sudo apt-get update
sudo apt-get install git build-essential
git clone --branch master --single-branch https://github.com/jonjamcam/JamTaba.git Jamtaba-Classic
cd Jamtaba-Classic
RUNNER_OS=Linux CERT='' bash PROJECTS/Standalone/build-unix.sh
./package/Jamtaba2
```

Keep the contents of `package/` together. The executable still uses the name `Jamtaba2`. The scanner is `VstScanner` and the editor is `Jamtaba2-ThemeEditor`. The script writes a dependency report to `package/dependencies.txt`. For another clean build, use a new checkout because the script creates the package directory.

## First run and troubleshooting

- Select the audio interface and check the input meter before entering a room. Check Transmit and camera settings before sharing.
- Let the first plug-in scan finish. Use **Preferences → VST → Scan plugins** after installing new plug-ins.
- If a library is missing, check `package/dependencies.txt`. For a build failure report the first compiler error, distribution version, `qmake -v` and `git rev-parse HEAD` in [Issues](https://github.com/jonjamcam/JamTaba/issues).
- For other distributions, the [Beta5 AppImage](https://github.com/jonjamcam/JamTaba/releases/tag/Beta5) is an older portable option. Its [packaging workflow](https://github.com/jonjamcam/JamTaba/blob/Beta5/.github/workflows/linux-beta5.yml) belongs to that tag.

## Optional static dependency staging

The following applies to a separate static build without `CONFIG+=jt_system_deps`. Skip this section for the commands above.

Set JAMTABA_LINUX_DEPS to an absolute prefix containing include/ and lib/.
Use matching headers and position-independent static archives for PortAudio,
Ogg, Vorbis, FFmpeg 4.x with x264, x264 and miniupnpc with the five-argument
UPNP_GetValidIGD API. The archive list is in standalone.pri. Minimp3 and
RtMidi come from the repository. Without a prefix the project looks under
libs/includes and libs/static/linux64.

Run ./check-deps.sh with the prefix set to inspect headers and ELF machine
types without building. This does not establish link compatibility.
The system also needs ALSA and zlib development files and Qt Core, GUI,
Widgets, Network, WebSockets, Concurrent, Multimedia and MultimediaWidgets.
Qt and system libraries can still be shared. Check dependency licenses,
source availability and runtime imports before distributing a package.
