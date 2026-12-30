#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/../.."
root=$PWD
out=${BUILD_DIR:-"$root/build/linux-vst3"}
mkdir -p "$out/core"
out=$(realpath "$out")
prefix=
if ! pkg-config --exists "libavcodec >= 58" "libavcodec < 59"; then
    prefix="$out/codecs"
    export PKG_CONFIG_PATH="$out/codecs/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
    if [[ ! -f "$prefix/lib/libavcodec.a" ]]; then
        bash PROJECTS/Vst3/linux-codecs.sh "$out/codecs"
    fi
fi
sdk="$out/sdk"
if [[ ! -d "$sdk/.git" ]]; then
    git clone --depth 1 --recursive --shallow-submodules --branch v3.7.14_build_55 \
        https://github.com/steinbergmedia/vst3sdk.git "$sdk"
fi
test "$(git -C "$sdk" rev-parse HEAD)" = 43b4e366ff84afc9b4247776acbf5e234683b77f
(cd "$out/core" && qmake "$root/PROJECTS/Vst3/ActivePluginCore.pro" CONFIG+=release "QMAKE_CXXFLAGS_RELEASE+=-g1" && make -s -j3)
cmake -S PROJECTS/Vst3 -B "$out/plugin" -DCMAKE_BUILD_TYPE=RelWithDebInfo \
    -DJT_FFMPEG_PREFIX="$prefix" -DVST3_SDK_ROOT="$sdk" -DPLUGIN_CORE_LIB="$out/core/libJamTabaPluginCore.a"
cmake --build "$out/plugin" --target JamtabaClassic -j3
bundle="$out/plugin/VST3/RelWithDebInfo/JamtabaClassic.vst3"
binary="$bundle/Contents/x86_64-linux/JamtabaClassic.so"
test -s "$binary"
ldd -r "$binary" > "$out/links.txt"
if grep -E 'not found|undefined symbol' "$out/links.txt"; then exit 1; fi
