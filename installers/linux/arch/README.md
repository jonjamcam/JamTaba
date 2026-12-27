# JamTaba Beta3 for Arch Linux (x86_64)

This binary package uses the original Beta3 Debian archive as a checksummed
source. makepkg extracts the standalone app and scanner without running
Debian maintainer scripts or importing debtap dependency mappings.

On a fully updated Arch system with base-devel installed, run these commands
as a regular user from this directory.

```sh
makepkg -s
pacman -Qip ./jamtaba2-beta-bin-*.pkg.tar.zst
sudo pacman -U ./jamtaba2-beta-bin-*.pkg.tar.zst
```

Cancel if prompted to remove gcc-libs. Never force an overwrite. If a legacy
dependency such as ffmpeg4.4 is unavailable, report the missing package and
distribution version. Do not substitute incompatible library versions.

The Arch Linux Beta3 package workflow tests installation in a fresh container
and checks ELF dependencies before uploading an artifact. It does not test
audio hardware or publish to Releases. For a new beta, update the source URL,
SHA-256 from GitHub release metadata, pkgver and dependencies together.
