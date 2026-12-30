#!/bin/bash
# Run only after both architectures and the plug-in validators passed.
set -euo pipefail
src=${1:?Universal directory required}
out=${2:?Empty output directory required}
test ! -e "$out"
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
root="$work/root"
app=Applications/Jamtaba2.app
au=Library/Audio/Plug-Ins/Components/JamTaba.component
vst=Library/Audio/Plug-Ins/VST3/JamtabaClassic.vst3
for cpu in arm64 x86_64; do
    for report in validator auval; do
        test -s "$src/$report-$cpu.txt"
    done
done
for path in "$app" "$au" "$vst"; do
    bundle="$src/${path##*/}"
    test -d "$bundle"
    mkdir -p "$root/${path%/*}"
    ditto "$bundle" "$root/$path"
    codesign --verify --deep --strict "$root/$path"
done
mkdir -p "$root/Library/Application Support/Jamtaba Classic"
cp src/Common/gui/qr/LICENSE.txt "$root/Library/Application Support/Jamtaba Classic/QR-License.txt"
# Keep the installation paths fixed even if an older copy is elsewhere.
pkgbuild --analyze --root "$root" "$work/components.plist"
python3 - "$work/components.plist" <<'PY'
import plistlib, sys
with open(sys.argv[1], 'rb') as f:
    bundles = plistlib.load(f)
def fixed(items):
    for item in items:
        item['BundleIsRelocatable'] = False
        fixed(item.get('ChildBundles', []))
fixed(bundles)
with open(sys.argv[1], 'wb') as f:
    plistlib.dump(bundles, f)
PY
name=Jamtaba-Classic-RC3-Universal.pkg
pkgbuild --root "$root" --install-location / --component-plist "$work/components.plist" \
    --identifier com.jamtaba.classic.desktop --version "1.2.65.${GITHUB_RUN_NUMBER:-1}" "$work/$name"
pkgutil --payload-files "$work/$name" | sed 's|^\./||' > "$work/files"
for path in "$app" "$au" "$vst"; do
    grep -Fxq "$path/Contents/Info.plist" "$work/files"
done
mkdir "$out"
cp "$src/minimum-os.txt" "$src/TESTING.md" "$out/"
mv "$work/$name" "$out/"
(cd "$out" && shasum -a 256 "$name" | tee SHA256SUMS)
