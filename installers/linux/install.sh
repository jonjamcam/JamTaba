#!/usr/bin/env bash
# Per-user installation. Keep previous Classic installations intact.
set -euo pipefail
cd "$(dirname "$0")"
if [[ $(uname -m) != x86_64 || $EUID -eq 0 ]]; then
    echo "Run this installer as your normal user on x86_64 Linux." >&2
    exit 1
fi
app=JamTaba2-RC3-x86_64.AppImage
dest="$HOME/.local/opt/JamtabaClassic-RC3"
menu="${XDG_DATA_HOME:-$HOME/.local/share}/applications/jamtaba-classic-rc3.desktop"
plugin="$HOME/.vst3/JamtabaClassic.vst3"
case "${1:-}" in
    "") ;;
    --vst3)
        source /etc/os-release
        if [[ "$ID:$VERSION_ID" != "$(cat distribution)" ]]; then
            echo "This VST3 targets $(cat distribution). Run without --vst3 for standalone only." >&2
            exit 1
        fi
        if [[ -e "$plugin" || -L "$plugin" ]]; then
            echo "Back up $plugin outside your DAW scan path first." >&2
            exit 1
        fi
        if ldd JamtabaClassic.vst3/Contents/x86_64-linux/JamtabaClassic.so | grep 'not found'; then
            echo "Missing plug-in dependencies. Install them or omit --vst3." >&2
            exit 1
        fi ;;
    *) echo "Usage: bash install.sh [--vst3]" >&2; exit 1 ;;
esac
sha256sum -c SHA256SUMS --quiet
for path in "$dest" "$menu"; do
    if [[ -e "$path" || -L "$path" ]]; then
        echo "Already present: $path. Move it aside before reinstalling." >&2
        exit 1
    fi
done
mkdir -p "$(dirname "$menu")" "$(dirname "$dest")"
mkdir "$dest"
install -m755 "$app" "$dest/"
install -m644 Jamtaba2.png QR-License.txt "$dest/"
cat > "$menu" <<EOF
[Desktop Entry]
Type=Application
Name=Jamtaba Classic RC3
Exec="$dest/$app"
Icon=$dest/Jamtaba2.png
Categories=AudioVideo;Audio;
Terminal=false
EOF
echo "Installed Jamtaba Classic RC3 in $dest."
if [[ "${1:-}" == --vst3 ]]; then
    mkdir -p "$HOME/.vst3"
    cp -a JamtabaClassic.vst3 "$plugin"
    echo "Rescan VST3 plug-ins in your DAW."
fi
