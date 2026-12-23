$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$prefix = 'C:\jt\qt'
New-Item -Type Directory -Force C:\jt | Out-Null
Push-Location C:\jt
try {
    Invoke-WebRequest https://download.qt.io/official_releases/jom/jom_1_1_3.zip -OutFile jom.zip
    if ((Get-FileHash jom.zip).Hash -ne '128fdd846fe24f8594eed37d1d8929a0ea78df563537c0c1b1861a635013fff8') { throw 'Unexpected jom archive' }
    Expand-Archive jom.zip jom
    $env:PATH = "C:\jt\jom;$prefix\bin;$env:PATH"
    $modules = [ordered]@{
        qtbase = '40143c189b7c1bf3c2058b77d00ea5c4e3be8b28'
        qtwebsockets = 'f73735911b2124ef16aa39228bf8f89ee900ba5d'
        qtmultimedia = 'fd30913d4601d12437404e1d20113a1ed6364ccc'
    }
    foreach ($module in $modules.Keys) {
        git clone --depth 1 -b v5.15.2 "https://github.com/qt/$module.git"
        if ((git -C $module rev-parse HEAD) -ne $modules[$module]) { throw "Unexpected $module" }
        Push-Location $module
        try {
            if ($module -eq 'qtbase') {
                .\configure.bat -prefix $prefix -opensource -confirm-license -platform win32-msvc -static -release -nomake tests -nomake examples -no-opengl -no-icu -no-openssl -no-dbus
            } else {
                qmake "$module.pro" 'CONFIG-=examples' 'CONFIG-=tests'
            }
            jom -j 4
            jom -j 1 install
            New-Item -Type Directory -Force "$prefix/notices/$module" | Out-Null
            Copy-Item LICENSE* "$prefix/notices/$module"
        } finally { Pop-Location }
    }
    if ((qmake -query QT_VERSION) -ne '5.15.2') { throw 'Invalid Qt version' }
    foreach ($module in 'Core','Widgets','WebSockets','Multimedia','MultimediaWidgets') {
        if (!(Test-Path "$prefix/lib/Qt5$module.lib")) { throw "Missing Qt5$module" }
    }
} finally { Pop-Location }
