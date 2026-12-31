# Classic RC4 integration checklist

The source baseline is the public RC3 installer candidate d993a52c, including the combined phone QR and Linux VST3 release bc87990e. Networking changes come from f5bb66f7. Existing RC3 packaging labels and release workflows remain in place until RC4 staging.

## Before release

- [ ] Run the NINJAM parser tests for short final fragments, combined frames and a session switch during dispatch. Repeat with the phone feature enabled and with qmake PHONE_QR_TEST=0.
- [ ] Join two rooms in succession while receiving audio. Verify the second login, remote strips, chat and meter reset. Repeat after an interrupted login and after leaving during an interval.
- [ ] In standalone and VST3, test VDO.Ninja phone QR with optional timing on and off. Change BPM and BPI, leave, rejoin and verify timing belongs to the new room. Verify native camera operation separately.
- [ ] Test the [Linux VST3](PROJECTS/Vst3/Linux.md) under X11 and XWayland. Scan, resize, detach, reopen, save and restore a DAW project. Test the standalone AppImage separately.
- [ ] Verify Windows standalone and VST3, including the prior startup warning documented in [RC3 notes](installers/RC3.md). Verify Universal macOS standalone, AU and VST3.
- [ ] Stage RC4 filenames, installer metadata, checksums, source archive and download links from one tested commit. Check each package before publishing.
