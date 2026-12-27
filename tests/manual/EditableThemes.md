# Editable themes

- [ ] Launch standalone with an old JamTaba 2 theme and check that it is copied
      into the Revival library without modifying the old folder.
- [ ] Verify existing Revival files win conflicts. Remove an imported custom
      theme and restart to check that the old copy is not imported again.
- [ ] Verify standalone, VST3 and the editor use the same folder. On Windows
      open **Theme → Open themes folder** and check
      `%LOCALAPPDATA%\JamTaba Revival\Themes`.
- [ ] Save an edit in one client and check the other sees it after restarting.

- [ ] Check that opening the folder leaves the selected theme unchanged.
- [ ] Copy Navy_nm to My.Studio_nm. Keep the images and fonts subfolders.
      The optional _nm suffix enables night maps and is hidden in the menu.
- [ ] Append a distinctive rule to General.css, for example
      `QMenuBar { background-color: #713287; }`. Save as UTF-8.
- [ ] Restart the application or DAW. Select My.Studio from Theme and check
      the menu bar color. Restart again to verify the selection.
- [ ] Change the color while closed and relaunch. Check that the new color
      appears. Check the edit survives installing a newer build.
- [ ] Move My.Studio_nm outside Themes while closed. Relaunch and verify
      that Navy loads and the custom entry is gone.

Built-in theme files are created only when missing. To restore a stock
theme, move its folder outside Themes while closed and start again.
