# Jamtaba Classic Theme Editor

Linux places `Jamtaba2-ThemeEditor` beside the standalone executable. macOS bundles it in `Jamtaba2.app/Contents/MacOS`. Install the Mac app in `/Applications` for discovery from a DAW.

The Windows standalone package includes Jamtaba2-ThemeEditor.exe. Open
**Theme → Theme editor…** from standalone or VST3. VST3 looks for the editor
in the default Windows standalone installation if it is not beside the host.
Running the editor directly opens the shared theme library when available.
Start either client once to create it. **Theme → Open themes folder** shows
the location. On Windows it is `%LOCALAPPDATA%\JamTaba Revival\Themes`.

1. Choose a theme. **Duplicate** creates a new theme from the current preview.
   Keep the suffix _nm for night maps.
2. With **Click preview to select** enabled, click a background, control,
   meter, chat message or waveform to jump to its settings. Click a tab to
   switch pages and select its style. **Show all** restores the full list.
   Turn off picking to try the controls normally. Selecting never edits colors.
   You can also expand a category or search by name, selector or property. Double-click a
   quick setting to choose a font or color. The CSS categories list shared
   and theme-specific declarations. Use **Edit…** for a single Qt stylesheet
   value or **Color…** for a color with optional transparency. CSS overrides
   follow quick settings, so an equally specific CSS override takes priority.
   The room, lobby, chat and looper previews use simulated data. Host-specific
   controls may differ. Check custom CSS in the client after saving.
3. **Reset entry** removes one override. **Restore base** removes all overrides
   in the preview. Save with Ctrl+S to commit changes, or discard on exit.
4. Restart the client and select the saved theme. Restart the host for VST3.
   Standalone and VST3 share the same Themes directory.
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
