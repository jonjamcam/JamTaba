#!/bin/bash
# Run from the repository root on an Apple Silicon Mac.
set -euo pipefail
python3 -B PROJECTS/mac/preflight.py
python3 -B PROJECTS/mac/test_universal.py
[[ $(uname -m) == arm64 ]] || { echo "Expected Apple Silicon" >&2; exit 1; }
arch -x86_64 /usr/bin/true || { echo "Rosetta is required for Intel build tools" >&2; exit 1; }
xcodebuild -version
xcrun --sdk macosx --show-sdk-version
for tool in clang++ lipo otool install_name_tool codesign ditto; do
    xcrun --find "$tool"
done
if [[ "${GITHUB_ACTIONS:-}" == true ]]; then
    test -x /usr/bin/auvaltool
    if [[ -z "${CERT:-}" && -z "${RC3_OUTPUT:-}" ]]; then
        echo "::warning::Build checks only. Supply test_certificate for a downloadable test package."
    fi
fi
if [[ -n "${CERT:-}" ]]; then
    printf %s "$CERT" | /usr/bin/base64 -D | /usr/bin/openssl x509 -inform DER -noout -checkend 0
fi
export JT_WORK
JT_WORK=$(mktemp -d "${RUNNER_TEMP:-${TMPDIR:-/tmp}}/jamtaba.XXXXXX")
echo "Build directory: $JT_WORK"
export HOMEBREW_NO_AUTO_UPDATE=1 HOMEBREW_NO_INSTALL_CLEANUP=1
# Separate prefixes avoid accidentally linking an ARM library into the Intel slice.
# Use the same bottle set on both architectures. New Homebrew releases
# dropped Intel installation and no longer publish Intel ffmpeg@4 bottles.
if [[ "${GITHUB_ACTIONS:-}" == true && "${RUNNER_ENVIRONMENT:-}" == github-hosted ]]; then
    export HOMEBREW_NO_INSTALL_FROM_API=1 HOMEBREW_NO_ANALYTICS=1
    export PATH=/usr/bin:/bin:/usr/sbin:/sbin
    snapshot() {
        git init -q "$1"
        git -C "$1" remote add origin "https://github.com/Homebrew/$2.git"
        git -C "$1" fetch -q --depth 1 origin "$3"
        git -C "$1" checkout -q --detach "$3"
    }
    snapshot "$JT_WORK/brew" brew 4135badeddc3899aa2e89d3ea1caee320c55d299
    snapshot "$JT_WORK/brew/Library/Taps/homebrew/homebrew-core" homebrew-core e2143822bb9620e29493bf3588705ac9d59af6b7
    # Keep the runner's preinstalled Cellar separate from the pinned packages.
    test ! -e /usr/local/Homebrew
    test ! -e /usr/local/bin/brew
    sudo mv /opt/homebrew "$JT_WORK/runner-brew"
    trap 'sudo mv /opt/homebrew "$JT_WORK/test-brew" && sudo mv "$JT_WORK/runner-brew" /opt/homebrew' EXIT
    sudo mkdir -p /opt/homebrew /usr/local/{Homebrew,bin,etc,include,lib,opt,sbin,share,share/man,share/man/man1,var,Cellar,Caskroom,Frameworks}
    sudo chown "$(id -un)" /opt/homebrew /usr/local/{Homebrew,bin,etc,include,lib,opt,sbin,share,share/man,share/man/man1,var,Cellar,Caskroom,Frameworks}
    cp -R "$JT_WORK/brew/." /opt/homebrew/
    mkdir -p /opt/homebrew/Caskroom
    cp -R "$JT_WORK/brew/." /usr/local/Homebrew/
    ln -s ../Homebrew/bin/brew /usr/local/bin/brew
    export PATH=/opt/homebrew/bin:$PATH
fi
test -x /opt/homebrew/bin/brew && test -x /usr/local/bin/brew || {
    echo "Install native and Intel Homebrew before running locally." >&2
    exit 1
}
git clone --recursive --depth 1 --shallow-submodules --branch v3.7.14_build_55 \
    https://github.com/steinbergmedia/vst3sdk.git "$JT_WORK/sdk"
test "$(git -C "$JT_WORK/sdk" rev-parse HEAD)" = 43b4e366ff84afc9b4247776acbf5e234683b77f
bash PROJECTS/Standalone/host-sdk.sh "$JT_WORK/host"
# Verify both dependency sets before spending time compiling either architecture.
run_slice() {
    local cpu=$1 phase=$2 prefix
    echo "Mac $cpu: $phase"
    prefix=/opt/homebrew
    if [[ "$cpu" == x86_64 ]]; then prefix=/usr/local; fi
    arch -"$cpu" /usr/bin/env -u HOMEBREW_PREFIX -u HOMEBREW_CELLAR -u HOMEBREW_REPOSITORY \
        PATH="$prefix/bin:/usr/bin:/bin:/usr/sbin:/sbin:/Applications/CMake.app/Contents/bin" \
        /bin/bash PROJECTS/mac/build-slice.sh "$cpu" "$phase"
}
for cpu in arm64 x86_64; do run_slice "$cpu" prepare; done
diff -u "$JT_WORK/arm64/required.txt" "$JT_WORK/x86_64/required.txt"
if [[ -n "${GITHUB_OUTPUT:-}" ]]; then echo 'deps_ready=true' >> "$GITHUB_OUTPUT"; fi
package="$JT_WORK/Universal"
mkdir "$package"
failed=0
for product in app au vst3; do
    # A fresh shell with errexit prevents failed checks from publishing a bundle.
    set +e
    (
        set -euo pipefail
        for cpu in arm64 x86_64; do run_slice "$cpu" "$product"; done
        dest="$JT_WORK/merged-$product"
        python3 PROJECTS/mac/universal.py merge "$JT_WORK/arm64/products-$product" "$JT_WORK/x86_64/products-$product" "$dest" "$product" | tee "$JT_WORK/$product-minimum.txt"
        if [[ "$product" == au && "${GITHUB_ACTIONS:-}" == true ]]; then
            target="$HOME/Library/Audio/Plug-Ins/Components/JamTaba.component"
            test ! -e "$target"
            mkdir -p "$(dirname "$target")"
            ditto "$dest/JamTaba.component" "$target"
            killall -u "$USER" AudioComponentRegistrar || true
            # Wait for the new registrar to discover the installed component.
            for attempt in {1..15}; do
                /usr/bin/auvaltool -a > "$JT_WORK/registered.txt"
                if grep -Eq "aufx[[:space:]]+smxr[[:space:]]+JTBA" "$JT_WORK/registered.txt"; then break; fi
                sleep 2
            done
            for cpu in arm64 x86_64; do
                arch -"$cpu" /usr/bin/auvaltool -v aufx smxr JTBA | tee "$dest/auval-$cpu.txt"
            done
        elif [[ "$product" == vst3 ]]; then
            for cpu in arm64 x86_64; do
                validator=$(find "$JT_WORK/$cpu/vst" -type f -name validator -print -quit)
                test -x "$validator"
                if ! arch -"$cpu" "$validator" "$dest/JamtabaClassic.vst3" | tee "$dest/validator-$cpu.txt"; then
                    if [[ "$cpu" == arm64 && "${GITHUB_ACTIONS:-}" == true ]]; then
                        /usr/bin/lldb -b -o run -k 'thread backtrace' -- "$validator" "$dest/JamtabaClassic.vst3" || true
                    fi
                    exit 1
                fi
            done
        fi
    )
    status=$?
    set -e
    if (( status )); then
        echo "::error::Universal build failed for $product"
        failed=1
        continue
    fi
    mv "$JT_WORK/merged-$product/"* "$package/"
    cat "$JT_WORK/$product-minimum.txt" >> "$package/minimum-os.txt"
done
test -s "$package/minimum-os.txt"
for cpu in arm64 x86_64; do
    cp "$JT_WORK/$cpu/versions.txt" "$package/versions-$cpu.txt"
done
cp PROJECTS/mac/TESTING.md "$package/"
if [[ -n "${RC3_OUTPUT:-}" ]]; then
    test "$failed" -eq 0
    bash PROJECTS/mac/package-rc1.sh "$package" "$RC3_OUTPUT"
fi
if [[ -n "${CERT:-}" ]]; then
    if [[ "${RC1_INSTALLER:-false}" == true ]]; then
        test "$failed" -eq 0 || exit 1
        bash PROJECTS/mac/package-rc1.sh "$package" "$JT_WORK/Classic-RC3"
        package="$JT_WORK/Classic-RC3"
    fi
    ditto -c -k --keepParent "$package" "$JT_WORK/test.zip"
    shasum -a 256 "$JT_WORK/test.zip"
    ssl=/opt/homebrew/opt/openssl@3/bin/openssl
    printf %s "$CERT" | "$ssl" base64 -d -A | "$ssl" x509 -inform DER -out "$JT_WORK/recipient.pem"
    "$ssl" cms -encrypt -binary -aes-256-cbc -in "$JT_WORK/test.zip" -outform DER -out "$JT_WORK/test.cms" "$JT_WORK/recipient.pem"
    mv "$JT_WORK/test.cms" test.cms
    if [[ -n "${GITHUB_OUTPUT:-}" ]]; then echo "package_ready=true" >> "$GITHUB_OUTPUT"; fi
fi
exit "$failed"
