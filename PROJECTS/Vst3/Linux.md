# Jamtaba Classic VST3 for Linux x86_64

This experimental effect runs inside a DAW. The RC2 standalone AppImage remains a separate download. The editor needs an X11 parent window and a VST3 host that supplies the Linux run loop. For Wayland desktops, use an XWayland host with Qt's xcb platform. Native Wayland embedding is unsupported.

## Try the plug-in

1. Close the DAW. Choose the [Linux VST3 workflow](../../.github/workflows/linux-vst3.yml) artifact matching your distribution. Unzip the GitHub artifact to obtain the tar archive.
2. Move any older Jamtaba Classic or Revival VST3 bundles outside the scan path. They share a plug-in ID. From the archive directory run

   ```sh
   mkdir -p ~/.vst3
   tar -xzf JamtabaClassic-linux-x86_64.vst3.tar.gz -C ~/.vst3
   ```

3. Keep the entire JamtabaClassic.vst3 directory together. Rescan VST3 plug-ins in the DAW and add Jamtaba Classic as an effect on a stereo track. Use one active instance at a time. Configure the audio device and sample rate in the DAW.
4. Before joining a room, verify your transmit and camera settings. Check stereo audio, open and reopen the editor, start and stop playback and try a sample-rate change.

The plug-in loads system libraries in the host process. For scan failures, check the output of `ldd ~/.vst3/JamtabaClassic.vst3/Contents/x86_64-linux/JamtabaClassic.so` for missing libraries. Use a native build if your distribution has different library versions. Avoid replacing the DAW's libraries.

## Build from the repository root

```sh
sudo apt-get update
sudo apt-get install build-essential git ca-certificates cmake pkg-config nasm \
  qtbase5-dev qtmultimedia5-dev libqt5websockets5-dev qttools5-dev-tools \
  libasound2-dev portaudio19-dev libogg-dev libvorbis-dev libavcodec-dev \
  libavformat-dev libswscale-dev libswresample-dev libavutil-dev libx264-dev \
  libminiupnpc-dev libx11-dev xvfb xauth
# The SDK requires CMake 3.25 or newer. On Ubuntu 22.04 install it first.
cmake --version
bash PROJECTS/Vst3/build-linux.sh
```

The script fetches Steinberg's pinned SDK. On systems with newer FFmpeg libraries it builds FFmpeg 4.4.6 in the build directory with position-independent code and libx264 enabled. Review GPL and component redistribution obligations before distributing a binary. No system libraries are replaced.

The bundle is in `build/linux-vst3/plugin/VST3/RelWithDebInfo/`. The CI test host loads the factory, activates the processor, sends 48 kHz stereo audio and embeds the editor twice under Xvfb. DAW-specific testing and live network sessions still require a real host.
