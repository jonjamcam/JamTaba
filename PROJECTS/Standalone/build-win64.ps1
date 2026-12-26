$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$root = (Resolve-Path "$PSScriptRoot/../..").Path
$env:PATH = "C:\jt\qt\bin;$env:PATH"
Copy-Item C:/jt/audio/portaudio.lib "$root/libs/static/win64-msvc"
New-Item -Type Directory -Force "$root/build/MixTest" | Out-Null
Push-Location "$root/build/MixTest"
try {
    qmake "$root/tests/auto/audio/StandaloneMix/StandaloneMix.pro" -spec win32-msvc "CONFIG+=release" "CONFIG-=debug"
    nmake /NOLOGO
    .\release\StandaloneMix.exe | Tee-Object "$root/routing.log"
} finally { Pop-Location }
foreach ($project in 'VstScanner','Standalone') {
    New-Item -Type Directory -Force "$root/build/$project" | Out-Null
    Push-Location "$root/build/$project"
    try {
        qmake "$root/PROJECTS/$project/$project.pro" -spec win32-msvc 'CONFIG+=release' 'CONFIG-=debug' "INCLUDEPATH+=$PSScriptRoot/compat" 'INCLUDEPATH+=C:/jt/audio/include' -after 'QMAKE_CXXFLAGS_RELEASE-=-GL' 'QMAKE_LFLAGS_RELEASE-=/LTCG' 'LIBS+=-lbcrypt -lsetupapi -luuid -loleaut32 -lavrt -lksuser -lMfplat -lmfuuid -lD3D9 -lMf -lDxva2 -lMfreadwrite -levr -lWtsapi32 -lwmcodecdspuuid'
        nmake /NOLOGO
    } finally { Pop-Location }
}
New-Item -Type Directory -Force package | Out-Null
& "$root/tools/JamTabaVideo/build.ps1" -Output "$root/package/JamTabaVideo"
foreach ($exe in 'Jamtaba2.exe','VstScanner.exe') {
    Copy-Item "build/Standalone/release/$exe" package
    if (!((dumpbin /headers "package/$exe") -match '8664 machine')) { throw "Expected x64 $exe" }
    $imports = dumpbin /dependents "package/$exe" | Tee-Object imports.log -Append
    if ($imports -match '^\s*(lib)?(Qt5|portaudio|avcodec|avutil|avformat|swscale|swresample|x264|ogg|vorbis|miniupnpc|stackwalker|minimp3).*\.dll') { throw 'Unexpected DLL' }
    Get-FileHash "package/$exe" | Format-List | Out-File imports.log -Append
}
Copy-Item C:/jt/audio/*.txt libs/notices
Copy-Item C:/jt/qt/notices/* libs/notices -Recurse
Copy-Item libs/notices,libs/versions.txt,imports.log,routing.log,PROJECTS/Standalone/BUILD65.md package -Recurse
# The hosted image may have no sound card. Report any startup dialog.
$env:PATH = ($env:PATH -split ';' | Where-Object { $_ -notmatch 'jt[\\/]qt' }) -join ';'
$process = Start-Process -FilePath "$pwd/package/Jamtaba2.exe" -WorkingDirectory "$pwd/package" -PassThru
try {
    Start-Sleep -Seconds 15
    $process.Refresh()
    if ($process.HasExited) { throw "Standalone exited on startup ($($process.ExitCode))" }
    "Startup after 15s - title [$($process.MainWindowTitle)] responding [$($process.Responding)]" | Tee-Object package/startup.log
    if ($process.MainWindowTitle -eq 'Fatal error!') {
        # main.cpp displays this modal when the hosted machine has no audio device.
        if (!$process.CloseMainWindow()) { throw 'Could not close audio warning' }
        Start-Sleep -Seconds 10
        $process.Refresh()
    }
    if ($process.HasExited -or !$process.Responding -or $process.MainWindowTitle -notlike 'JamTaba*') {
        throw "Expected responsive JamTaba window, got [$($process.MainWindowTitle)] exit [$($process.ExitCode)]"
    }
    "Main window [$($process.MainWindowTitle)] responding [$($process.Responding)]" | Tee-Object package/startup.log -Append
} finally {
    if (!$process.HasExited) { $process.Kill() }
}
