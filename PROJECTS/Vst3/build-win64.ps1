# Run in a VS 2022 x64 developer shell with the dependencies installed.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$QtRoot,
    [Parameter(Mandatory)][string]$SdkRoot
)
$ErrorActionPreference = 'Stop'
function Invoke-Checked([string]$Tool, [string[]]$Arguments) {
    & $Tool @Arguments
    if ($LASTEXITCODE -ne 0) { throw "$Tool failed ($LASTEXITCODE)" }
}
$root = (Resolve-Path "$PSScriptRoot/../..").Path
$qt = (Resolve-Path $QtRoot).Path
$sdk = (Resolve-Path $SdkRoot).Path
$qmake = "$qt/bin/qmake.exe"
$libs = "$root/libs/static/win64-msvc"
foreach ($tool in 'cl','nmake','cmake') { Get-Command $tool -ErrorAction Stop | Out-Null }
foreach ($file in @($qmake,"$sdk/CMakeLists.txt","$root/libs/includes","$qt/lib/Qt5Core.lib")) {
    if (!(Test-Path -LiteralPath $file)) { throw "Missing prerequisite $file" }
}
foreach ($lib in 'minimp3','vorbisfile','vorbis','ogg','x264','avcodec','avutil','avformat','swscale','swresample','stackwalker','miniupnpc') {
    if (!(Test-Path "$libs/$lib.lib")) { throw "Missing $libs/$lib.lib" }
}
$work = Join-Path $root 'build-plugin-core'
$out = Join-Path $root 'build-vst3-win64'
New-Item -ItemType Directory -Force -Path $work | Out-Null
$oldPath = $env:PATH
Push-Location $work
try {
    $env:PATH = "$qt/bin;$oldPath"
    Invoke-Checked $qmake @("$PSScriptRoot/ActivePluginCore.pro",'-spec','win32-msvc','CONFIG+=release','CONFIG-=debug','QMAKE_CXXFLAGS_RELEASE+=-Z7')
    Invoke-Checked 'nmake' @('/NOLOGO')
    $core = (Resolve-Path "$work/release/JamTabaPluginCore.lib").Path
    Invoke-Checked 'cmake' @('-S',$PSScriptRoot,'-B',$out,'-G','Visual Studio 17 2022','-A','x64',"-DVST3_SDK_ROOT:PATH=$sdk","-DCMAKE_PREFIX_PATH:PATH=$qt","-DPLUGIN_CORE_LIB:FILEPATH=$core",'-DSMTG_CREATE_PLUGIN_LINK=OFF')
    Invoke-Checked 'cmake' @('--build',$out,'--config','Release','--target','JamTabaRevival','validator','--parallel','4')
    $validator = Get-ChildItem $out -Recurse -Filter validator.exe | Select-Object -First 1
    if (!$validator) { throw 'Validator missing' }
    $bundle = (Resolve-Path "$out/VST3/Release/JamTabaRevival.vst3").Path
    & $validator.FullName $bundle 2>&1 | Tee-Object -FilePath "$root/validator.log"
    if ($LASTEXITCODE -ne 0) { throw "Validator failed ($LASTEXITCODE)" }
    Write-Output "Validated $bundle"
} finally {
    Pop-Location
    $env:PATH = $oldPath
}
