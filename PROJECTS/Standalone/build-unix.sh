#!/usr/bin/env bash
set -euo pipefail
projects=(VstScanner Standalone ThemeEditor)
if [[ "$RUNNER_OS" == macOS ]]; then
    exec bash PROJECTS/mac/build-universal.sh
else
    sudo apt-get update -qq
    sudo apt-get install -y qtbase5-dev qtmultimedia5-dev libqt5websockets5-dev qttools5-dev-tools libasound2-dev portaudio19-dev libogg-dev libvorbis-dev libavcodec-dev libavformat-dev libswscale-dev libswresample-dev libavutil-dev libx264-dev libminiupnpc-dev
fi
sdk="$PWD/desktop/host"
bash PROJECTS/Standalone/host-sdk.sh "$sdk"
qmake -v
for project in "${projects[@]}"; do
    mkdir -p "desktop/$project"
    (cd "desktop/$project" && qmake "../../PROJECTS/$project/$project.pro" CONFIG+=release CONFIG+=jt_system_deps "VST3_HOST_SDK=$sdk" && make -k -j3 -s)
done
mkdir package
cp desktop/Standalone/{Jamtaba2,VstScanner} package/
cp desktop/ThemeEditor/Jamtaba2-ThemeEditor package/
cp "$sdk/pluginterfaces/LICENSE.txt" package/VST3-host-interfaces.txt
ldd package/Jamtaba2 package/VstScanner package/Jamtaba2-ThemeEditor | tee package/dependencies.txt
if grep -q 'not found' package/dependencies.txt; then exit 1; fi
if [[ -n "$CERT" ]]; then
    tar czf test.tar.gz -C package .
    printf %s "$CERT" | openssl base64 -d -A | openssl x509 -inform DER -out recipient.pem
    openssl cms -encrypt -binary -aes-256-cbc -in test.tar.gz -outform DER -out test.cms recipient.pem
fi
