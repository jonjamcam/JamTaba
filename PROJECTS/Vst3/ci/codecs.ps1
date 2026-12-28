$ErrorActionPreference = 'Stop'
$PSNativeCommandUseErrorActionPreference = $true
$root = (Resolve-Path "$PSScriptRoot/../../..").Path
$include = "$root/libs/includes"
$lib = "$root/libs/static/win64-msvc"
$notices = "$root/libs/notices"
New-Item -Type Directory -Force C:\jt,$lib,$notices,"$include/stackwalker","$include/minimp3" | Out-Null
Push-Location C:\jt
try {
    git clone --depth 1 -b 2022.02.23 https://github.com/microsoft/vcpkg.git ports
    if ((git -C ports rev-parse HEAD) -ne 'b86c0c35b88e2bf3557ff49dc831689c2f085090') { throw 'Unexpected ports tree' }
    # Newer vcpkg recognizes MSVC 14.4x as v143. Keep the legacy codec recipes.
    git -C ports fetch --depth 1 origin refs/tags/2024.11.16
    git -C ports checkout FETCH_HEAD -- scripts bootstrap-vcpkg.bat ports
    git -C ports checkout HEAD -- ports/ffmpeg ports/x264 ports/libogg ports/libvorbis ports/miniupnpc
    $manifest = 'ports/ports/ffmpeg/vcpkg.json'
    $ffmpeg = Get-Content $manifest -Raw | ConvertFrom-Json -AsHashtable
    $ffmpeg.dependencies += @(@{ name = 'vcpkg-cmake-get-vars'; host = $true })
    $ffmpeg | ConvertTo-Json -Depth 20 | Set-Content $manifest
    # Avoid retired MSYS2 archive URLs in the historic vcpkg scripts.
    C:\msys64\usr\bin\bash.exe -lc 'pacman -Sy --needed --noconfirm make diffutils perl autoconf automake libtool pkgconf mingw-w64-x86_64-pkgconf'
    @'
function(vcpkg_acquire_msys out_msys_root)
    set("${out_msys_root}" "C:/msys64" PARENT_SCOPE)
endfunction()
'@ | Set-Content ports/scripts/cmake/vcpkg_acquire_msys.cmake
    $env:VCPKG_ROOT = 'C:\jt\ports'
    $env:CMAKE_POLICY_VERSION_MINIMUM = '3.5'
    $env:VCPKG_DISABLE_METRICS = '1'
    @'
set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE dynamic)
set(VCPKG_LIBRARY_LINKAGE static)
set(VCPKG_BUILD_TYPE release)
set(VCPKG_PLATFORM_TOOLSET v143)
'@ | Set-Content ports/triplets/jt64.cmake
    .\ports\bootstrap-vcpkg.bat -disableMetrics
    .\ports\vcpkg.exe install --triplet jt64 libogg libvorbis miniupnpc 'ffmpeg[core,avcodec,avformat,swscale,swresample,gpl,x264]'
    .\ports\vcpkg.exe list | Tee-Object "$root/libs/versions.txt"
    $stage = 'C:/jt/ports/installed/jt64'
    foreach ($name in 'ogg','vorbis','vorbisfile','miniupnpc','x264','avcodec','avformat','avutil','swscale','swresample') {
        $file = Get-ChildItem "$stage/lib" -Filter *.lib | Where-Object BaseName -Match "^(lib)?${name}([_-]?static)?$" | Select-Object -First 1
        if (!$file) { throw "Missing $name" }
        Copy-Item $file.FullName "$lib/$name.lib"
    }
    if (Test-Path "$stage/lib/vorbisenc.lib") {
        lib.exe /NOLOGO "/OUT:$lib/combined.lib" "$lib/vorbis.lib" "$stage/lib/vorbisenc.lib"
        Move-Item -Force "$lib/combined.lib" "$lib/vorbis.lib"
    }
    foreach ($name in 'ogg','vorbis','ffmpeg') {
        Copy-Item "$stage/include" "$include/$name" -Recurse
    }
    Copy-Item "$stage/include/miniupnpc" "$include/miniupnp" -Recurse
    Get-ChildItem "$stage/share" -Recurse -Filter copyright | ForEach-Object {
        Copy-Item $_.FullName "$notices/$($_.Directory.Name).txt"
    }
    git init walker
    git -C walker fetch --depth 1 https://github.com/JochenKalmbach/StackWalker.git 7af402408202a5c00021fd57e18e39e7e6f11062
    git -C walker checkout FETCH_HEAD
    Copy-Item walker/LICENSE "$notices/StackWalker.txt"
    Copy-Item walker/Main/StackWalker/StackWalker.h "$include/stackwalker"
    cl.exe /nologo /c /O2 /MD /EHsc walker/Main/StackWalker/StackWalker.cpp
    lib.exe /NOLOGO "/OUT:$lib/stackwalker.lib" StackWalker.obj
    $mp3 = "$root/src/Common/minimp3"
    Copy-Item "$mp3/LGPL.txt" "$notices/minimp3.txt"
    Copy-Item "$mp3/minimp3.h" "$include/minimp3"
    cl.exe /nologo /c /O2 /MD "$mp3/minimp3.c"
    lib.exe /NOLOGO "/OUT:$lib/minimp3.lib" minimp3.obj
} finally { Pop-Location }
