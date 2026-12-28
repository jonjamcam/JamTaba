$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$dest = 'C:/jt/audio'
git clone -q --depth 1 -b 2026.07.29 https://github.com/microsoft/vcpkg.git C:/jt/audio-ports
Push-Location C:/jt/audio-ports
try {
    if ((git rev-parse HEAD) -ne '9e593bb18ea69cc5095e012465dcd675a822ed0d') { throw 'Unexpected port revision' }
    $env:VCPKG_ROOT = $pwd.Path
    .\bootstrap-vcpkg.bat -disableMetrics
    # The asio feature adds ASIO without disabling PortAudio's other Windows hosts.
    $port = 'ports/portaudio/portfile.cmake'
    $recipe = Get-Content $port -Raw
    $anchor = '-DPA_LIBNAME_ADD_SUFFIX=OFF'
    if (!$recipe.Contains($anchor)) { throw 'Unexpected PortAudio recipe' }
    $recipe.Replace($anchor, "$anchor -DPA_USE_DS=OFF -DPA_USE_WMME=OFF -DPA_USE_WASAPI=OFF -DPA_USE_WDMKS=OFF") |
        Set-Content $port -Encoding utf8
    .\vcpkg.exe install 'portaudio[asio]:x64-windows-static-md'
    $stage = 'installed/x64-windows-static-md'
    New-Item -Type Directory -Force $dest | Out-Null
    Copy-Item "$stage/include" $dest -Recurse
    $lib = Get-ChildItem "$stage/lib/portaudio*.lib" | Select-Object -First 1
    $symbols = dumpbin /linkermember:1 $lib.FullName | Out-String
    if ($symbols -notmatch 'PaAsio_Initialize' -or $symbols -match 'Pa(WinMme|WinDs|Wasapi|WinWdm)_Initialize') {
        throw 'Expected an ASIO-only PortAudio library'
    }
    Write-Host 'Verified ASIO-only PortAudio host symbols'
    Copy-Item $lib.FullName "$dest/portaudio.lib"
    foreach ($name in 'asiosdk','portaudio') {
        Copy-Item "$stage/share/$name/copyright" "$dest/$name.txt"
    }
    .\vcpkg.exe list | Set-Content "$dest/audio-versions.txt"
} finally { Pop-Location }
