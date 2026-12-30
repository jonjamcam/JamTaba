; Pass /DBUILD_ID=<short commit> and verify the uninstall file list against the staged package.

Unicode true
!include "MUI2.nsh"
!include "x64.nsh"
!define KEY "Software\Microsoft\Windows\CurrentVersion\Uninstall\JamtabaClassic"
!define APP "$PROGRAMFILES64\Jamtaba Classic"
!define PLUG "$COMMONFILES64\VST3\JamtabaClassic.vst3"
Name "Jamtaba Classic RC3 | Windows x64"
OutFile "Jamtaba-Classic-RC3-x64-Setup.exe"
VIProductVersion "1.2.0.3"
VIAddVersionKey /LANG=1033 "ProductName" "Jamtaba Classic"
VIAddVersionKey /LANG=1033 "ProductVersion" "RC3"
VIAddVersionKey /LANG=1033 "FileVersion" "RC3 (${BUILD_ID})"
VIAddVersionKey /LANG=1033 "FileDescription" "Jamtaba Classic RC3 Windows x64 Setup"
VIAddVersionKey /LANG=1033 "LegalCopyright" "Jamtaba contributors"
RequestExecutionLevel admin
SetCompressor /FINAL /SOLID lzma
!define MUI_ICON "Jamtaba2.ico"
!define MUI_UNICON "Jamtaba2.ico"
!define MUI_ABORTWARNING
!define MUI_WELCOMEPAGE_TITLE "Jamtaba Classic RC3$\r$\nWindows x64 setup"
!define MUI_WELCOMEPAGE_TEXT "Build ${BUILD_ID}  |  Standalone 65 + VST3 64$\r$\n$\r$\nClose JamTaba and your DAW. Remove the old Revival VST3 from the scan path before use. This edition uses separate preferences.$\r$\n$\r$\nTransmit defaults to ON. Check your microphone and camera before joining a room."
!insertmacro MUI_PAGE_WELCOME
!insertmacro MUI_PAGE_COMPONENTS
!insertmacro MUI_PAGE_INSTFILES
!insertmacro MUI_PAGE_FINISH
!insertmacro MUI_UNPAGE_CONFIRM
!insertmacro MUI_UNPAGE_INSTFILES
!insertmacro MUI_LANGUAGE "English"
Function .onInit
  SetRegView 64
  SetShellVarContext all
  StrCpy $INSTDIR "${APP}"
  ${IfNot} ${RunningX64}
    MessageBox MB_ICONSTOP "This package requires 64-bit Windows."
    Abort
  ${EndIf}
  ReadRegDWORD $0 HKLM "SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64" "Installed"
  ${If} $0 != 1
    MessageBox MB_YESNO|MB_ICONQUESTION "Microsoft Visual C++ x64 runtime was not detected. Open Microsoft's runtime download and exit setup? Choose No to continue if already installed." IDNO ready
    ExecShell "open" "https://aka.ms/vs/17/release/vc_redist.x64.exe"
    Abort
  ${EndIf}
  ready:
  IfFileExists "$INSTDIR\*.*" 0 done
    MessageBox MB_ICONSTOP "The Jamtaba Classic folder already exists. Uninstall the previous Classic installation first."
    Abort
  done:
FunctionEnd
Section "-Preflight"
  SectionGetFlags 1 $0
  SectionGetFlags 2 $1
  IntOp $2 $0 | $1
  IntOp $2 $2 & 1
  ${If} $2 == 0
    Abort "Select at least one component."
  ${EndIf}
  IntOp $1 $1 & 1
  ${If} $1 == 1
    IfFileExists "${PLUG}" conflict 0
    IfFileExists "${PLUG}\*.*" conflict clear
    conflict:
    MessageBox MB_ICONSTOP "JamtabaClassic.vst3 already exists. Back it up outside the VST3 folder first."
    Abort
    clear:
  ${EndIf}
  SetOutPath "$INSTDIR"
  File "README.txt"
  WriteUninstaller "$INSTDIR\Uninstall.exe"
  WriteRegStr HKLM "${KEY}" "DisplayName" "Jamtaba Classic RC3 (x64)"
  WriteRegStr HKLM "${KEY}" "InstallLocation" "$INSTDIR"
  WriteRegStr HKLM "${KEY}" "DisplayIcon" "$INSTDIR\Uninstall.exe"
  WriteRegStr HKLM "${KEY}" "DisplayVersion" "RC3 65 + 64 (${BUILD_ID})"
  WriteRegStr HKLM "${KEY}" "UninstallString" '"$INSTDIR\Uninstall.exe"'
  WriteRegDWORD HKLM "${KEY}" "NoModify" 1
  WriteRegDWORD HKLM "${KEY}" "NoRepair" 1
SectionEnd
Section "Standalone, scanner and Theme Editor" SECAPP
  SetOutPath "$INSTDIR\Standalone"
  File /r "Standalone\*"
  CreateShortcut "$SMPROGRAMS\Jamtaba Classic Theme Editor.lnk" "$INSTDIR\Standalone\Jamtaba2-ThemeEditor.exe"
  CreateShortcut "$SMPROGRAMS\Jamtaba Classic.lnk" "$INSTDIR\Standalone\Jamtaba2.exe"
SectionEnd
Section "VST3 plugin for REAPER and other hosts" SECVST
  SetOutPath "$INSTDIR\VST3"
  File /r "VST3\notices"
  File "VST3\*.log"
  File "VST3\*.txt"
  File "VST3\*.md"
  SetOutPath "${PLUG}"
  File /r "VST3\JamtabaClassic.vst3\*"
SectionEnd
Section "Uninstall"
  SetShellVarContext all
  SetRegView 64
  StrCpy $INSTDIR "${APP}"
  SetOutPath "$TEMP"
  IfFileExists "$INSTDIR\Standalone\Jamtaba2.exe" 0 skipStandalone
  Delete "$SMPROGRAMS\Jamtaba Classic Theme Editor.lnk"
  Delete "$SMPROGRAMS\Jamtaba Classic.lnk"
  Delete "$INSTDIR\Standalone\notices\qtwebsockets\LICENSE.GPL3"
  Delete "$INSTDIR\Standalone\notices\qtwebsockets\LICENSE.GPL2"
  Delete "$INSTDIR\Standalone\notices\qtwebsockets\LICENSE.LGPL3"
  Delete "$INSTDIR\Standalone\notices\qtwebsockets\LICENSE.GPL3-EXCEPT"
  Delete "$INSTDIR\Standalone\notices\qtbase\LICENSE.GPL3"
  Delete "$INSTDIR\Standalone\notices\qtbase\LICENSE.GPL2"
  Delete "$INSTDIR\Standalone\notices\qtbase\LICENSE.LGPL3"
  Delete "$INSTDIR\Standalone\notices\qtbase\LICENSE.FDL"
  Delete "$INSTDIR\Standalone\notices\qtbase\LICENSE.LGPLv3"
  Delete "$INSTDIR\Standalone\notices\qtbase\LICENSE.GPL3-EXCEPT"
  Delete "$INSTDIR\Standalone\notices\qtbase\LICENSE.QT-LICENSE-AGREEMENT"
  Delete "$INSTDIR\Standalone\notices\qtmultimedia\LICENSE.GPL3"
  Delete "$INSTDIR\Standalone\notices\qtmultimedia\LICENSE.GPL2"
  Delete "$INSTDIR\Standalone\notices\qtmultimedia\LICENSE.LGPL3"
  Delete "$INSTDIR\Standalone\notices\qtmultimedia\LICENSE.FDL"
  Delete "$INSTDIR\Standalone\notices\qtmultimedia\LICENSE.GPL3-EXCEPT"
  RMDir "$INSTDIR\Standalone\notices\qtwebsockets"
  Delete "$INSTDIR\Standalone\notices\StackWalker.txt"
  Delete "$INSTDIR\Standalone\notices\audio-versions.txt"
  Delete "$INSTDIR\Standalone\notices\VST3-host-interfaces.txt"
  Delete "$INSTDIR\Standalone\Jamtaba2-ThemeEditor.exe"
  Delete "$INSTDIR\Standalone\notices\minimp3.txt"
  Delete "$INSTDIR\Standalone\notices\libogg.txt"
  Delete "$INSTDIR\Standalone\notices\miniupnpc.txt"
  Delete "$INSTDIR\Standalone\notices\portaudio.txt"
  RMDir "$INSTDIR\Standalone\notices\qtbase"
  Delete "$INSTDIR\Standalone\notices\libvorbis.txt"
  Delete "$INSTDIR\Standalone\notices\x264.txt"
  Delete "$INSTDIR\Standalone\notices\ffmpeg.txt"
  Delete "$INSTDIR\Standalone\notices\asiosdk.txt"
  RMDir "$INSTDIR\Standalone\notices\qtmultimedia"
  RMDir "$INSTDIR\Standalone\notices"
  Delete "$INSTDIR\Standalone\imports.log"
  Delete "$INSTDIR\Standalone\VstScanner.exe"
  Delete "$INSTDIR\Standalone\routing.log"
  Delete "$INSTDIR\Standalone\Jamtaba2.exe"
  Delete "$INSTDIR\Standalone\BUILD65.md"
  Delete "$INSTDIR\Standalone\versions.txt"
  Delete "$INSTDIR\Standalone\startup.log"
  RMDir "$INSTDIR\Standalone"
  skipStandalone:
  IfFileExists "$INSTDIR\VST3\validator.log" 0 skipVST3
  Delete "${PLUG}\Contents\Resources\moduleinfo.json"
  Delete "${PLUG}\Contents\x86_64-win\JamtabaClassic.vst3"
  Delete "$INSTDIR\VST3\notices\qtwebsockets\LICENSE.GPL3"
  Delete "$INSTDIR\VST3\notices\qtwebsockets\LICENSE.GPL2"
  Delete "$INSTDIR\VST3\notices\qtwebsockets\LICENSE.LGPL3"
  Delete "$INSTDIR\VST3\notices\qtwebsockets\LICENSE.GPL3-EXCEPT"
  Delete "$INSTDIR\VST3\notices\qtbase\LICENSE.GPL3"
  Delete "$INSTDIR\VST3\notices\qtbase\LICENSE.GPL2"
  Delete "$INSTDIR\VST3\notices\qtbase\LICENSE.LGPL3"
  Delete "$INSTDIR\VST3\notices\qtbase\LICENSE.FDL"
  Delete "$INSTDIR\VST3\notices\qtbase\LICENSE.LGPLv3"
  Delete "$INSTDIR\VST3\notices\qtbase\LICENSE.GPL3-EXCEPT"
  Delete "$INSTDIR\VST3\notices\qtbase\LICENSE.QT-LICENSE-AGREEMENT"
  Delete "$INSTDIR\VST3\notices\qtmultimedia\LICENSE.GPL3"
  Delete "$INSTDIR\VST3\notices\qtmultimedia\LICENSE.GPL2"
  Delete "$INSTDIR\VST3\notices\qtmultimedia\LICENSE.LGPL3"
  Delete "$INSTDIR\VST3\notices\qtmultimedia\LICENSE.FDL"
  Delete "$INSTDIR\VST3\notices\qtmultimedia\LICENSE.GPL3-EXCEPT"
  RMDir "${PLUG}\Contents\Resources"
  RMDir "${PLUG}\Contents\x86_64-win"
  RMDir "$INSTDIR\VST3\notices\qtwebsockets"
  Delete "$INSTDIR\VST3\notices\StackWalker.txt"
  Delete "$INSTDIR\VST3\notices\minimp3.txt"
  Delete "$INSTDIR\VST3\notices\libogg.txt"
  Delete "$INSTDIR\VST3\notices\miniupnpc.txt"
  Delete "$INSTDIR\VST3\notices\VST3.txt"
  RMDir "$INSTDIR\VST3\notices\qtbase"
  Delete "$INSTDIR\VST3\notices\libvorbis.txt"
  Delete "$INSTDIR\VST3\notices\x264.txt"
  Delete "$INSTDIR\VST3\notices\ffmpeg.txt"
  RMDir "$INSTDIR\VST3\notices\qtmultimedia"
  Delete "${PLUG}\desktop.ini"
  Delete "${PLUG}\PlugIn.ico"
  RMDir "${PLUG}\Contents"
  RMDir "$INSTDIR\VST3\notices"
  Delete "$INSTDIR\VST3\imports.log"
  RMDir "${PLUG}"
  Delete "$INSTDIR\VST3\validator.log"
  Delete "$INSTDIR\VST3\versions.txt"
  Delete "$INSTDIR\VST3\BUILD64.md"
  RMDir "$INSTDIR\VST3"
  skipVST3:

  Delete "$INSTDIR\README.txt"
  Delete "$INSTDIR\Uninstall.exe"
  RMDir "$INSTDIR"
  DeleteRegKey HKLM "${KEY}"
SectionEnd
