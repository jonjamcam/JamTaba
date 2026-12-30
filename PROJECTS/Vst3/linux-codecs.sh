#!/usr/bin/env bash
# Build the legacy FFmpeg API locally on distributions shipping newer ABIs.
set -euo pipefail
prefix=${1:?Expected an absolute install prefix}
src="$prefix/src"
if [[ ! -d "$src/.git" ]]; then
    git clone --depth 1 --branch n4.4.6 https://github.com/FFmpeg/FFmpeg.git "$src"
fi
cd "$src"
test "$(git rev-parse HEAD)" = 44b04492bfc83215e136f2a68783bff71d328692
./configure --prefix="$prefix" --enable-static --disable-shared --enable-pic --disable-asm \
  --disable-programs --disable-doc --disable-debug --disable-autodetect \
  --disable-avdevice --disable-avfilter --disable-network --disable-everything \
  --enable-gpl --enable-libx264 --enable-encoder=libx264 --enable-decoder=h264 \
  --enable-parser=h264 --enable-muxer=matroska,mp4,mpegts,h264 \
  --enable-demuxer=matroska,mov,mpegts,h264 --enable-protocol=file
make -s -j3
make -s install
