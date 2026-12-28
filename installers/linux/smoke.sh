#!/usr/bin/env bash
set -euo pipefail
cat /etc/os-release
if command -v pacman; then
    pacman -Syu --noconfirm xorg-server-xvfb xorg-xwininfo fontconfig libglvnd alsa-lib ttf-dejavu
else
    export DEBIAN_FRONTEND=noninteractive
    apt-get update -qq
    apt-get install -y --no-install-recommends xvfb x11-utils libgl1 libegl1 libfontconfig1 libasound2-dev fonts-dejavu-core
fi
cp /build/*.AppImage .
sha256sum -c /build/SHA256SUMS
chmod +x *.AppImage
./*.AppImage --appimage-extract >/dev/null
for bin in Jamtaba2 VstScanner; do
    ldd "squashfs-root/usr/bin/$bin" > links
    if grep 'not found' links; then exit 1; fi
done
export DISPLAY=:91
Xvfb :91 -screen 0 1280x800x24 -nolisten tcp &
sleep 2
./*.AppImage --appimage-extract-and-run >startup.log 2>&1 &
pid=$!
trap 'tail -40 startup.log; kill "$pid" 2>/dev/null || true' EXIT
sleep 12
kill -0 "$pid"
xwininfo -root -tree | tee windows
grep -i jamtaba windows
