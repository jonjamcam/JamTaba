#!/usr/bin/env bash
set -euo pipefail
qmake -v
export JAMTABA_LINUX_DEPS="$PWD/out/deps"
mkdir -p out/{Standalone,VstScanner,deps/lib,deps/include}
for lib in portaudio vorbisfile vorbisenc vorbis ogg avformat avcodec swscale swresample avutil x264 miniupnpc; do
    file=$(find /usr /opt /root -name "lib$lib.a" -print -quit)
    echo "$lib $file"
    test -f "$file"
    ln -s "$file" "out/deps/lib/lib$lib.a"
    inc=$(dirname "$(dirname "$file")")/include
    if [[ -d "$inc" ]]; then cp -asn "$inc/." out/deps/include/; fi
done
for target in VstScanner Standalone; do
    (cd "out/$target" && qmake "../../PROJECTS/$target/$target.pro" CONFIG+=release && make -s -j3)
done
ldd out/Standalone/Jamtaba2
if ldd out/Standalone/Jamtaba2 | grep -E 'lib(Qt5|avcodec|avformat|avutil|swscale|swresample)|not found'; then exit 1; fi
apt-get update -qq
apt-get install -y -qq curl
export APPIMAGE_EXTRACT_AND_RUN=1
curl -fsSL https://github.com/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/linuxdeploy-x86_64.AppImage -o linuxdeploy
curl -fsSL https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage -o appimagetool
chmod +x linuxdeploy appimagetool
cat > Jamtaba2.desktop <<'EOF'
[Desktop Entry]
Type=Application
Name=JamTaba 2 Beta5
Exec=Jamtaba2
Icon=Jamtaba2
Categories=AudioVideo;Audio;
EOF
cp installers/linux/Jamtaba2.png .
extra=()
for lib in libssl.so.1.1 libcrypto.so.1.1; do
    path=$(ldconfig -p | awk -v name="$lib" '$1==name && /x86-64/ {print $NF}')
    test -f "$path"
    extra+=(--library "$path")
done
./linuxdeploy --appdir AppDir --desktop-file Jamtaba2.desktop --icon-file Jamtaba2.png \
    --executable out/Standalone/Jamtaba2 --executable out/Standalone/VstScanner "${extra[@]}"
name=JamTaba2-Beta5-x86_64.AppImage
ARCH=x86_64 ./appimagetool --no-appstream AppDir "$name"
sha256sum "$name" > SHA256SUMS
