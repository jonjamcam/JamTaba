#!/bin/bash
# Run in a native or translated shell with a matching Homebrew prefix.
set -euo pipefail
cpu=$1
[[ "$(uname -m)" == "$cpu" ]]
root=$PWD
build="$JT_WORK/$cpu"
out="$build/products"
mkdir -p "$out"
echo "$cpu: $(brew --prefix)"
brew install qt@5 ffmpeg@4 x264 libogg libvorbis portaudio miniupnpc pkgconf cmake openssl@3
qt=$(brew --prefix qt@5)
export PATH="$qt/bin:$PATH"
export PKG_CONFIG_PATH="$(brew --prefix ffmpeg@4)/lib/pkgconfig:$(brew --prefix)/lib/pkgconfig"
export MACOSX_DEPLOYMENT_TARGET=12.0
export JT_QT="$qt"
export JT_PLUGINS
JT_PLUGINS=$(qmake -query QT_INSTALL_PLUGINS)
brew list --formula --versions > "$build/versions.txt"
lipo "$qt/lib/QtCore.framework/QtCore" -verify_arch "$cpu"
qmake -v
pkg-config --modversion libavformat miniupnpc
[[ $(pkg-config --modversion libavformat) == 58.* ]]

project() {
    local dir=$1 file=$2
    shift 2
    mkdir -p "$build/$dir"
    (cd "$build/$dir"
     qmake "$root/PROJECTS/$file" CONFIG+=release CONFIG+=jt_system_deps \
       "QMAKE_APPLE_DEVICE_ARCHS=$cpu" JT_MAC_TARGET=12.0 "$@"
     make -ks -j3)
}

for proj in VstScanner AUScanner Standalone; do
    project "$proj" "$proj/$proj.pro"
done
ditto "$build/Standalone/Jamtaba2.app" "$out/Jamtaba2.app"
for exe in Jamtaba2 VstScanner AUScanner; do
    test -x "$out/Jamtaba2.app/Contents/MacOS/$exe"
done

# Rebuild moc, uic and resources with the installed Qt instead of relying on
# the legacy Xcode project's desktop paths and generated Qt 5.6 sources.
project cocoa Vst3/ActivePluginCore.pro CONFIG+=jt_mac_plugin CONFIG+=jt_au
component="$out/JamTaba.component/Contents"
view="$component/Resources/CocoaJamTabaView.bundle/Contents"
mkdir -p "$component/MacOS" "$view/MacOS"
sed 's/$(PRODUCT_BUNDLE_IDENTIFIER)/com.jamtaba.audiounit.JamTaba/g' PROJECTS/AUPlugin/Info.plist > "$component/Info.plist"
sed 's/$(PRODUCT_BUNDLE_IDENTIFIER)/com.jamtaba.audiounit.CocoaJamTabaView/g' PROJECTS/AUPlugin/CocoaJamTabaView.plist > "$view/Info.plist"
cp PROJECTS/Jamtaba.icns "$component/Resources/"
/usr/libexec/PlistBuddy -c 'Set :AudioComponents:0:version 65792' "$component/Info.plist"
ui=$(find "$build/cocoa" -type f -name '*CocoaJamTabaView.dylib' -print -quit)
test -n "$ui"
cp "$ui" "$view/MacOS/CocoaJamTabaView"
sdk=AU_SDK/AUPublic
clang++ -std=c++17 -arch "$cpu" -fblocks -bundle -include Carbon/Carbon.h \
    -I PROJECTS/AUPlugin -I src/Plugins/AU/AUSource -I AU_SDK/PublicUtility \
    -I "$sdk/AUBase" -I "$sdk/Utility" -I "$sdk/OtherBases" \
    src/Plugins/AU/AUSource/JamTaba.cpp "$sdk"/AUBase/*.cpp \
    "$sdk"/Utility/*.cpp "$sdk"/OtherBases/AUEffectBase.cpp \
    AU_SDK/PublicUtility/{CAStreamBasicDescription,CAAudioChannelLayout,CABufferList,CADebugger,CADebugMacros,CADebugPrintf,CAGuard,CAHostTimeBase,CAMutex,CAXException,CAVectorUnit}.cpp \
    -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreFoundation \
    -framework Carbon -framework Accelerate -o "$component/MacOS/JamTaba"

project core Vst3/ActivePluginCore.pro CONFIG+=jt_mac_plugin
cmake -DCMAKE_POLICY_VERSION_MINIMUM=3.5 -S PROJECTS/Vst3 -B "$build/vst" -G Xcode \
    -DCMAKE_OSX_ARCHITECTURES="$cpu" -DCMAKE_OSX_DEPLOYMENT_TARGET=12.0 \
    -DCMAKE_PREFIX_PATH="$qt" -DVST3_SDK_ROOT="$JT_WORK/sdk" \
    -DPLUGIN_CORE_LIB="$build/core/libJamTabaPluginCore.a"
cmake --build "$build/vst" --config Release --target JamTabaRevival validator --parallel 3
ditto "$build/vst/VST3/Release/JamTabaRevival.vst3" "$out/JamTabaRevival.vst3"
python3 PROJECTS/mac/universal.py stage "$out" "$cpu"
