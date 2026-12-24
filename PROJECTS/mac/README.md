# Universal 2 build path

Source preparation only. Nothing here establishes a successful build or a
supported macOS version. Use the manual workflow on revival-build-64 with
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
