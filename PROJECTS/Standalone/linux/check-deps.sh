#!/bin/bash
# Read-only checks for a staged Linux x86-64 prefix.
set -eu
export LC_ALL=C
here=$(cd "$(dirname "$0")" && pwd)
prefix=${JAMTABA_LINUX_DEPS:?Set JAMTABA_LINUX_DEPS to the dependency prefix}
command -v readelf >/dev/null || { echo "GNU readelf required" >&2; exit 2; }
failed=0
report() { echo "$1" >&2; failed=1; }
archives=$(sed -n 's/^JT_ARCHIVES = //p' "$here/standalone.pri")
test -n "$archives" || exit 2
for name in $archives; do
    file="$prefix/lib/lib$name.a"
    if [[ ! -r "$file" ]]; then
        report "Missing $file"
    elif ! headers=$(readelf -h "$file") || ! awk '
        /Class:/ {classes++; if ($2 != "ELF64") bad=1}
        /Machine:/ {machines++; if ($0 !~ /X86-64/) bad=1}
        END {exit (bad || !classes || classes != machines)}
    ' <<< "$headers"; then
        report "Expected x86-64 objects in $file"
    fi
done
for header in portaudio.h pa_linux_alsa.h ogg/ogg.h vorbis/{codec,vorbisenc,vorbisfile}.h \
    miniupnpc/{miniupnpc,upnpcommands,upnperrors}.h libavcodec/avcodec.h \
    libavformat/avformat.h libavutil/avutil.h libswscale/swscale.h libswresample/swresample.h; do
    test -r "$prefix/include/$header" || report "Missing $prefix/include/$header"
done
if ! grep -Eq '^#define[[:space:]]+LIBAVFORMAT_VERSION_MAJOR[[:space:]]+58([[:space:]]|$)' "$prefix/include/libavformat/version.h"; then
    report "Expected FFmpeg 4.x (libavformat 58)"
fi
exit "$failed"
