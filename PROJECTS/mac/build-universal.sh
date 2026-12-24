#!/bin/bash
# Run from the repository root on an Apple Silicon Mac.
set -euo pipefail
[[ $(uname -m) == arm64 ]] || { echo "Expected Apple Silicon" >&2; exit 1; }
arch -x86_64 /usr/bin/true || { echo "Rosetta is required for Intel build tools" >&2; exit 1; }
export JT_WORK
JT_WORK=$(mktemp -d "${RUNNER_TEMP:-${TMPDIR:-/tmp}}/jamtaba.XXXXXX")
echo "Build directory: $JT_WORK"
export HOMEBREW_NO_AUTO_UPDATE=1 HOMEBREW_NO_INSTALL_CLEANUP=1
# Separate prefixes avoid accidentally linking an ARM library into the Intel slice.
if [[ ! -x /usr/local/bin/brew && "${GITHUB_ACTIONS:-}" == true ]]; then
    # Use Homebrew's official Intel installer only on an ephemeral hosted runner.
    git clone --depth 1 https://github.com/Homebrew/install.git "$JT_WORK/installer"
    NONINTERACTIVE=1 arch -x86_64 /bin/bash "$JT_WORK/installer/install.sh"
fi
test -x /opt/homebrew/bin/brew && test -x /usr/local/bin/brew || {
    echo "Install native and Intel Homebrew before running locally." >&2
    exit 1
}
git clone --recursive --depth 1 --shallow-submodules --branch v3.7.14_build_55 \
    https://github.com/steinbergmedia/vst3sdk.git "$JT_WORK/sdk"
test "$(git -C "$JT_WORK/sdk" rev-parse HEAD)" = 43b4e366ff84afc9b4247776acbf5e234683b77f
for cpu in arm64 x86_64; do
    prefix=/opt/homebrew
    if [[ "$cpu" == x86_64 ]]; then prefix=/usr/local; fi
    arch -"$cpu" /usr/bin/env -u HOMEBREW_PREFIX -u HOMEBREW_CELLAR -u HOMEBREW_REPOSITORY \
        PATH="$prefix/bin:/usr/bin:/bin:/usr/sbin:/sbin:/Applications/CMake.app/Contents/bin" \
        /bin/bash PROJECTS/mac/build-slice.sh "$cpu"
done
package="$JT_WORK/Universal"
python3 PROJECTS/mac/universal.py merge "$JT_WORK/arm64/products" "$JT_WORK/x86_64/products" "$package" | tee "$JT_WORK/minimum-os.txt"
for cpu in arm64 x86_64; do
    cp "$JT_WORK/$cpu/versions.txt" "$package/versions-$cpu.txt"
done
cp "$JT_WORK/minimum-os.txt" PROJECTS/mac/TESTING.md "$package/"
# auval discovers components by registration, so use an isolated hosted account.
if [[ "${GITHUB_ACTIONS:-}" == true ]]; then
    target="$HOME/Library/Audio/Plug-Ins/Components/JamTaba.component"
    test ! -e "$target"
    mkdir -p "$(dirname "$target")"
    ditto "$package/JamTaba.component" "$target"
    killall -u "$USER" AudioComponentRegistrar || true
fi
for cpu in arm64 x86_64; do
    validator=$(find "$JT_WORK/$cpu/vst" -type f -name validator -print -quit)
    test -x "$validator"
    arch -"$cpu" "$validator" "$package/JamTabaRevival.vst3" | tee "$package/validator-$cpu.txt"
    if [[ "${GITHUB_ACTIONS:-}" == true ]]; then
        arch -"$cpu" /usr/bin/auvaltool -v aufx smxr JTBA | tee "$package/auval-$cpu.txt"
    fi
done
if [[ -n "${CERT:-}" ]]; then
    ditto -c -k --keepParent "$package" "$JT_WORK/test.zip"
    shasum -a 256 "$JT_WORK/test.zip"
    ssl=/opt/homebrew/opt/openssl@3/bin/openssl
    printf %s "$CERT" | "$ssl" base64 -d -A | "$ssl" x509 -inform DER -out "$JT_WORK/recipient.pem"
    "$ssl" cms -encrypt -binary -aes-256-cbc -in "$JT_WORK/test.zip" -outform DER -out test.cms "$JT_WORK/recipient.pem"
fi
