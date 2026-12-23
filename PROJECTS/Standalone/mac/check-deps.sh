#!/bin/bash
# Read-only inspection. Never invoke qmake, a compiler or a package manager.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
prefix=${JAMTABA_MAC_DEPS:?Set JAMTABA_MAC_DEPS to the staged dependency prefix}
arch=${1:-$(uname -m)}
case "$arch" in arm64|x86_64) ;; *) echo "Expected arm64 or x86_64" >&2; exit 2;; esac
failed=0
missing() { echo "$1" >&2; failed=1; }
archives=$(sed -n 's/^MAC_ARCHIVES = //p' "$here/../../mac-standalone.pri")
test -n "$archives" || exit 2
for name in $archives; do
    archive="$prefix/lib/lib$name.a"
    if [[ ! -r "$archive" ]]; then
        missing "Missing $archive"
    elif ! lipo "$archive" -verify_arch "$arch"; then
        missing "Cannot verify $arch in $archive"
    fi
done
for header in portaudio.h pa_mac_core.h ogg/ogg.h vorbis/{codec,vorbisenc,vorbisfile}.h \
    miniupnpc/{miniupnpc,upnpcommands,upnperrors}.h libavcodec/avcodec.h \
    libavformat/avformat.h libavutil/avutil.h libswscale/swscale.h libswresample/swresample.h; do
    test -r "$prefix/include/$header" || missing "Missing $prefix/include/$header"
done
# The video sources still use AVStream::codec and av_register_all.
if ! grep -Eq '^#define[[:space:]]+LIBAVFORMAT_VERSION_MAJOR[[:space:]]+58([[:space:]]|$)' "$prefix/include/libavformat/version.h"; then
    missing "Expected FFmpeg 4.x (libavformat 58)"
fi
exit "$failed"
