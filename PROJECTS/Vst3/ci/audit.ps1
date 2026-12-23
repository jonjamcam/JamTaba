$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$binary = 'build-vst3-win64/VST3/Release/JamTabaRevival.vst3/Contents/x86_64-win/JamTabaRevival.vst3'
$headers = dumpbin /headers $binary
if (!($headers -match '8664 machine')) { throw 'Expected x64 binary' }
$imports = dumpbin /dependents $binary | Tee-Object imports.log
$imports | Write-Output
if ($imports -match '^\s*(lib)?(Qt5|avcodec|avutil|avformat|swscale|swresample|x264|ogg|vorbis|miniupnpc|stackwalker|minimp3).*\.dll') {
    throw 'Unexpected shared dependency'
}
if (!($imports -match '(VCRUNTIME140|MSVCP140)')) { throw 'Expected MSVC runtime' }
Copy-Item C:/jt/qt/notices/* libs/notices -Recurse
Copy-Item C:/jt/sdk/LICENSE.txt libs/notices/VST3.txt
Get-FileHash $binary | Format-List | Out-File imports.log -Append
