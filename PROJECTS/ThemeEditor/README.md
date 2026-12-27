# JamTaba Theme Editor

The Windows standalone package includes Jamtaba2-ThemeEditor.exe. Open
**Theme → Theme editor…** from standalone or VST3. VST3 looks for the editor
in the default Windows standalone installation if it is not beside the host.
You can also run the editor directly and select the Themes directory shown
by **Theme → Open themes folder**. Start the client once to create that folder.

1. Choose a theme. **Duplicate** creates a new theme from the current preview.
   Keep the suffix _nm for night maps.
2. Choose a color or font. The offline sample uses JamTaba faders and simulated
   levels. No audio device or server is involved. It previews a room and its
   controls. Host-specific widgets and custom stylesheet rules may differ.
3. Use the arrow to reset a single entry. **Restore base** removes all overrides
   in the preview. Save with Ctrl+S to commit changes, or discard on exit.
4. Restart the client and select the saved theme. Restart the host for VST3.
   Standalone and VST3 have separate Themes directories.
5. **Export** writes the preview as a new folder with the base CSS, images and
   fonts. **Import** copies a trusted theme folder into the current library.
   Use a new name. Existing folders are never replaced. Symbolic links are
   unsupported. Only share assets you have permission to redistribute.

The editor owns Editor.css. Keep hand edits in the original CSS files.
An unrecognized Editor.css will block editing until moved aside. Earlier
clients without Editor.css support will display only the base theme.

## Build and test

Run qmake on PROJECTS/ThemeEditor/ThemeEditor.pro using Qt 5.15 Widgets
and build with the platform make tool. The Windows standalone workflow
builds this target automatically. The editor takes optional arguments
`<Themes directory> <theme folder name>`.

For the isolated regression test, build tests/auto/ThemeEditor/ThemeEditorTest.pro
in a separate directory. Run ThemeEditorTest with the absolute path of
src/resources/css/themes to include the seven bundled previews. Set
QT_QPA_PLATFORM=offscreen for headless environments with that Qt plugin.
