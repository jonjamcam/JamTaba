# Universal 2 build path

Source preparation only. Nothing here establishes a successful build or a
supported macOS version. Use the manual workflow on master with
platform=macos. The registered workflow retains its historical Windows name.
The job uses one standard Apple Silicon runner. No push trigger is configured.

The job needs Xcode, the macOS SDK, Python 3, Rosetta 2, and separate Apple
Silicon and Intel Homebrew installations. On an ephemeral hosted runner the
script provisions the Intel prefix if missing. A local build expects both
prefixes to exist. From the repository root, run
`bash PROJECTS/mac/build-universal.sh` on an Apple Silicon Mac when authorized.
It installs Qt 5, FFmpeg 4 and related dependencies in both prefixes. It needs
formulae available for both architectures. Homebrew patch levels can change.
Use the same Qt and dependency versions on both sides. The Steinberg SDK
checkout is checked against the pinned v3.7.14_build_55 commit.

Each build uses its own qmake tree, SDK build tree and native package search
paths. The standalone app includes both scanners. The AU uses Apple's bundled
utility source and a separately built Cocoa editor. The old Xcode project
with absolute Qt paths is not used. The VST3 uses the shared processor and
Qt bridge with an NSView container. The legacy AU and VST3 are separate
implementations. The VST3 Windows MIDI clock and Windows power display are
platform-specific.

The builder collects shared dependencies, rewrites non-system load commands,
requires matching binary trees, merges corresponding files with lipo, and
checks both slices and their dependencies. It signs inside out with ad-hoc
signatures. The requested deployment target is 12.0. The per-CPU floor in
minimum-os.txt includes linked libraries, which can require newer versions.
Architectural checks cannot confirm host behavior or older OS compatibility.

The hosted job runs Steinberg validation and auval under both architectures.
Local runs skip AU registration to avoid overwriting a user's installed AU.
Validate locally after installing the component with
`auval -v aufx smxr JTBA` under each applicable architecture. Check TESTING.md.

The workflow publishes only an encrypted test artifact when a test_certificate
is provided. Supply the base64 DER public certificate only. Retain its private
key outside the repository and runner. The decrypted payload is a ZIP.
For external distribution, review redistribution rights, notices, corresponding
source and relinking obligations for all bundled dependencies, obtain the
necessary signing identities and notarize the final package. This workflow
does not grant those rights or provide Developer ID signing.

## Readiness checks

From the repository root, these checks do not compile or install anything.

```sh
python3 -B PROJECTS/mac/preflight.py
python3 -B PROJECTS/mac/test_universal.py
```

The manual Mac job checks the host, Xcode and Rosetta, then prepares both
prefixes before compiling. It checks QtCore, Cocoa and AVFoundation slices,
pkg-config modules, FFmpeg ABI and matching direct dependency versions.
Verified Homebrew downloads can be reused after a later compiler or validator
failure. This cache contains downloads only, not installed software.

## Private test handoff

For a downloadable build, generate a fresh certificate on the operator's
machine before dispatch. Keep the key and certificate until the ZIP has been
recovered. Never commit or upload the private key.

```sh
umask 077
mkdir -p "$HOME/JamTaba-Mac-test"
cd "$HOME/JamTaba-Mac-test"
# Use a fresh directory for each run to avoid overwriting an existing key.
test ! -e recipient.key && openssl req -x509 -newkey rsa:3072 -nodes -days 7 \
  -subj /CN=JamTabaMacTest -keyout recipient.key -out recipient.pem
openssl x509 -in recipient.pem -outform DER | openssl base64 -A
```

Use that last line of output for test_certificate, platform macos and
branch master. Leave distribute off. Without a certificate, the
manual workflow runs validation only and does not upload binaries.
Each format is staged, merged and verified independently. If a format fails,
the job stays red but can still upload an encrypted archive of the formats
that passed. Check minimum-os.txt for the included products.
Use the run ID within the two-day artifact window. Use
OpenSSL 3 for CMS decryption.

```sh
gh run download "$RUN_ID" -R jonjamcam/JamTaba -n "private-test-$RUN_ID" -D "$RUN_ID"
openssl cms -decrypt -binary -inform DER -in "$RUN_ID/test.cms" \
  -recip recipient.pem -inkey recipient.key -out "$RUN_ID/Universal.zip"
shasum -a 256 "$RUN_ID/Universal.zip"
unzip -tq "$RUN_ID/Universal.zip"
```

Compare the hash with the Mac job log. Send the verified ZIP privately to
the tester, including TESTING.md and validator logs for each included plug-in.

## RC1 installer

Use public master and the recipient certificate described above. Keep the
private key outside the repository. Dispatch only when ready to compile.

```sh
gh workflow run windows-vst3.yml -R jonjamcam/JamTaba --ref master \
  -f platform=macos -f mac_rc1=true -f distribute=false \
  -f test_certificate="$(openssl x509 -in recipient.pem -outform DER | openssl base64 -A)"
```

Check the run SHA before distribution. RC1 requires all three products and
both architectures to pass. Download and decrypt as above. The RC1 ZIP
contains the installer, checksum, minimum OS report and testing notes.
Validator output remains in the Actions logs. Verify SHA256SUMS after
extraction and test installation on a clean Mac before publishing.
Ad-hoc signatures and an unsigned installer can trigger Gatekeeper.
Developer ID signing and Apple notarization are separate release steps.
No automatic release or experimental video branch is involved.
