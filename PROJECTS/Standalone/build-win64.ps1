param([switch]$EditorOnly, [switch]$PhoneQrTest, [string]$Vst3HostSdk = "")
$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$root = (Resolve-Path "$PSScriptRoot/../..").Path
$env:PATH = "C:\jt\qt\bin;$env:PATH"
if (!$EditorOnly) {
    Copy-Item C:/jt/audio/portaudio.lib "$root/libs/static/win64-msvc"
    New-Item -Type Directory -Force "$root/build/MixTest" | Out-Null
    Push-Location "$root/build/MixTest"
    try {
        qmake "$root/tests/auto/audio/StandaloneMix/StandaloneMix.pro" -spec win32-msvc "CONFIG+=release" "CONFIG-=debug"
        nmake /NOLOGO
        .\release\StandaloneMix.exe | Tee-Object "$root/routing.log"
    } finally { Pop-Location }
}
$projects = if ($EditorOnly) { 'ThemeEditor' } else { 'VstScanner','Standalone','ThemeEditor' }
foreach ($project in $projects) {
    New-Item -Type Directory -Force "$root/build/$project" | Out-Null
    Push-Location "$root/build/$project"
    try {
        $hostArgs = @()
        if ($project -ne 'ThemeEditor' -and $Vst3HostSdk) {
            $hostArgs = @("VST3_HOST_SDK=$($Vst3HostSdk.Replace('\','/'))")
        }
        if ($PhoneQrTest -and $project -eq 'Standalone') { $hostArgs += 'PHONE_QR_TEST=1' }
        qmake "$root/PROJECTS/$project/$project.pro" @hostArgs -spec win32-msvc 'CONFIG+=release' 'CONFIG-=debug' "INCLUDEPATH+=$PSScriptRoot/compat" 'INCLUDEPATH+=C:/jt/audio/include' -after 'QMAKE_CXXFLAGS_RELEASE-=-GL' 'QMAKE_LFLAGS_RELEASE-=/LTCG' 'LIBS+=-lbcrypt -lsetupapi -luuid -loleaut32 -lavrt -lksuser -lMfplat -lmfuuid -lD3D9 -lMf -lDxva2 -lMfreadwrite -levr -lWtsapi32 -lwmcodecdspuuid'
        nmake /NOLOGO
    } finally { Pop-Location }
}
New-Item -Type Directory -Force package | Out-Null
$executables = if ($EditorOnly) { 'Jamtaba2-ThemeEditor.exe' } else { 'Jamtaba2.exe','VstScanner.exe','Jamtaba2-ThemeEditor.exe' }
foreach ($exe in $executables) {
    $target = if ($exe -eq 'Jamtaba2-ThemeEditor.exe') { 'ThemeEditor' } else { 'Standalone' }
    Copy-Item "build/$target/release/$exe" package
    if (!((dumpbin /headers "package/$exe") -match '8664 machine')) { throw "Expected x64 $exe" }
    $imports = dumpbin /dependents "package/$exe" | Tee-Object imports.log -Append
    if ($imports -match '^\s*(lib)?(Qt5|portaudio|avcodec|avutil|avformat|swscale|swresample|x264|ogg|vorbis|miniupnpc|stackwalker|minimp3).*\.dll') { throw 'Unexpected DLL' }
    Get-FileHash "package/$exe" | Format-List | Out-File imports.log -Append
}
if (!$EditorOnly) {
    if ($Vst3HostSdk) {
        Copy-Item "$Vst3HostSdk/pluginterfaces/LICENSE.txt" libs/notices/VST3-host-interfaces.txt
    }
    Copy-Item C:/jt/audio/*.txt libs/notices
    Copy-Item C:/jt/qt/notices/* libs/notices -Recurse
    Copy-Item libs/notices,libs/versions.txt,imports.log,routing.log,PROJECTS/Standalone/BUILD65.md package -Recurse
    # The hosted image may have no sound card. Report any startup dialog.
    $env:PATH = ($env:PATH -split ';' | Where-Object { $_ -notmatch 'jt[\\/]qt' }) -join ';'
    if ($PhoneQrTest) { Copy-Item "$root/src/Common/gui/qr/LICENSE.txt" package/notices/Nayuki-QR.txt }
    $process = Start-Process -FilePath "$pwd/package/Jamtaba2.exe" -WorkingDirectory "$pwd/package" -PassThru
    try {
        Start-Sleep -Seconds 15
        $process.Refresh()
        if ($process.HasExited) { throw "Standalone exited on startup ($($process.ExitCode))" }
        "Startup after 15s - title [$($process.MainWindowTitle)] responding [$($process.Responding)]" | Tee-Object package/startup.log
        if ($process.MainWindowTitle -in @('Fatal error!', 'Fatal error! - Jamtaba Classic')) {
            # main.cpp displays this modal when the hosted machine has no audio device.
            if (!$process.CloseMainWindow()) { throw 'Could not close audio warning' }
            Start-Sleep -Seconds 10
            $process.Refresh()
        }
        if ($process.HasExited -or !$process.Responding -or $process.MainWindowTitle -notlike 'Jamtaba Classic*') {
            throw "Expected responsive JamTaba window, got [$($process.MainWindowTitle)] exit [$($process.ExitCode)]"
        }
        "Main window [$($process.MainWindowTitle)] responding [$($process.Responding)]" | Tee-Object package/startup.log -Append
    } finally {
        if (!$process.HasExited) { $process.Kill() }
    }
}
# Launch the packaged editor without a client or an audio device.
$editor = Start-Process -FilePath "$pwd/package/Jamtaba2-ThemeEditor.exe" -ArgumentList @(('"{0}"' -f "$root/src/resources/css/themes"), 'Navy_nm') -PassThru
try {
    Start-Sleep -Seconds 5
    $editor.Refresh()
    if ($editor.HasExited -or !$editor.Responding -or $editor.MainWindowTitle -notlike 'Jamtaba Classic Theme Editor*') {
        throw "Expected responsive theme editor, got [$($editor.MainWindowTitle)]"
    }
    "Theme editor [$($editor.MainWindowTitle)] responding [$($editor.Responding)]" | Tee-Object package/startup.log -Append
} finally {
    if (!$editor.HasExited) { $editor.Kill() }
}
