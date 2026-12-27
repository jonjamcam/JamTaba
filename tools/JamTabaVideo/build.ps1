param([Parameter(Mandatory)][string]$Output)
$ErrorActionPreference = 'Stop'
$version = '1.0.2903.40'
$work = Join-Path ([IO.Path]::GetTempPath()) ([guid]::NewGuid().ToString())
New-Item -ItemType Directory -Path $work | Out-Null
Invoke-WebRequest "https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/$version/microsoft.web.webview2.$version.nupkg" -OutFile "$work/wv.zip"
if ((Get-FileHash "$work/wv.zip").Hash -ne 'ef128016dd1e51c59178c827ed5b8aa3322c57afa8675d930f8109505542ad74') {
    throw 'Unexpected WebView2 package'
}
Expand-Archive "$work/wv.zip" "$work/sdk"
New-Item -ItemType Directory -Force "$Output/media" | Out-Null
Copy-Item "$work/sdk/lib/net462/Microsoft.Web.WebView2.Core.dll","$work/sdk/lib/net462/Microsoft.Web.WebView2.WinForms.dll","$work/sdk/build/native/x64/WebView2Loader.dll","$work/sdk/LICENSE.txt","$PSScriptRoot/README.md" $Output
Copy-Item "$PSScriptRoot/index.html","$PSScriptRoot/test.webm" "$Output/media"
$compiler = "$env:WINDIR/Microsoft.NET/Framework64/v4.0.30319/csc.exe"
$source = (Get-Item -LiteralPath (Join-Path $PSScriptRoot 'JamTabaVideo.cs')).FullName
Push-Location -LiteralPath $Output
try {
    & $compiler /nologo /target:winexe /platform:x64 /codepage:65001 /out:JamTabaVideo.exe '/r:System.dll,System.Core.dll,System.Drawing.dll,System.Windows.Forms.dll,Microsoft.Web.WebView2.Core.dll,Microsoft.Web.WebView2.WinForms.dll' $source
    if ($LASTEXITCODE -or !(Test-Path JamTabaVideo.exe)) { throw 'Video helper compilation failed' }
} finally { Pop-Location }
