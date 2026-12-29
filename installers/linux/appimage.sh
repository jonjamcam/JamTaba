#!/usr/bin/env bash
set -euo pipefail
qmake -v
export SDK="$PWD/out/host"
bash PROJECTS/Standalone/host-sdk.sh "$SDK"
export JAMTABA_LINUX_DEPS=/usr/local
mkdir -p out/{Standalone,VstScanner}
(cd out/VstScanner && qmake ../../PROJECTS/VstScanner/VstScanner.pro CONFIG+=release "VST3_HOST_SDK=$SDK" && make -s -j3)
(cd out/Standalone && qmake ../../PROJECTS/Standalone/Standalone.pro CONFIG+=release "VST3_HOST_SDK=$SDK" \
    CONFIG+=precompile_header "PRECOMPILED_HEADER=$PWD/../../src/Common/PreCompiledHeaders.h" \
    && make -s -j3)
ldd out/Standalone/Jamtaba2
if ldd out/Standalone/Jamtaba2 | grep -E 'lib(Qt5|avcodec|avformat|avutil|swscale|swresample)|not found'; then exit 1; fi
apt-get update -qq
apt-get install -y -qq curl
export APPIMAGE_EXTRACT_AND_RUN=1
curl -fsSL https://github.com/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/linuxdeploy-x86_64.AppImage -o linuxdeploy
curl -fsSL https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage -o appimagetool
echo 'c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d  linuxdeploy' | sha256sum -c -
echo 'ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0  appimagetool' | sha256sum -c -
chmod +x linuxdeploy appimagetool
cat > Jamtaba2.desktop <<'EOF'
[Desktop Entry]
Type=Application
Name=JamTaba 2 RC1 build 2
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
install -Dm644 "$SDK/pluginterfaces/LICENSE.txt" AppDir/usr/share/licenses/Jamtaba2/VST3-host-interfaces.txt
name=JamTaba2-RC1-build2-x86_64.AppImage
ARCH=x86_64 ./appimagetool --no-appstream AppDir "$name"
sha256sum "$name" > SHA256SUMS
