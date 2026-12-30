cmake_minimum_required(VERSION 3.19)
project(JamtabaClassicVST3 VERSION 1.0.0 LANGUAGES C CXX)
set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VST3_HOSTING_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VSTGUI_SUPPORT OFF CACHE BOOL "" FORCE)
if(APPLE OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
    if(APPLE)
        enable_language(OBJCXX)
    endif()
    set(CMAKE_CXX_STANDARD 17)
    set(SMTG_CREATE_PLUGIN_LINK OFF CACHE BOOL "" FORCE)
    set(SMTG_RUN_VST_VALIDATOR OFF CACHE BOOL "" FORCE)
endif()
add_subdirectory("${VST3_SDK_ROOT}" sdk)
find_package(Qt5 REQUIRED COMPONENTS Core Gui Network WebSockets Widgets Concurrent Multimedia MultimediaWidgets)
set(CMAKE_AUTOMOC ON)
set(AUDIO_CORE "${CMAKE_CURRENT_SOURCE_DIR}/../../src/Common/audio/core")
set(JAMTABA_QRC "${CMAKE_CURRENT_SOURCE_DIR}/../../src/resources/jamtaba.qrc")
if(NOT EXISTS "${JAMTABA_QRC}")
    message(FATAL_ERROR "Original JamTaba resource file missing")
endif()
qt5_add_resources(JAMTABA_RESOURCES "${JAMTABA_QRC}")
smtg_add_vst3plugin(JamtabaClassic prototype.cpp ${JAMTABA_RESOURCES})
target_include_directories(JamtabaClassic PRIVATE "${AUDIO_CORE}" "${AUDIO_CORE}/../..")
if(APPLE OR CMAKE_SYSTEM_NAME STREQUAL "Linux")
    find_package(PkgConfig REQUIRED)
    if(JT_FFMPEG_PREFIX AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
        # Resolve the private archives by full path. CMake can otherwise pick a
        # newer system .so even when pkg-config found the correct .pc file.
        pkg_check_modules(JT_CODECS REQUIRED IMPORTED_TARGET vorbisfile vorbisenc vorbis ogg x264 miniupnpc)
        foreach(lib avformat avcodec swscale swresample avutil)
            list(APPEND JT_FFMPEG_LIBS "${JT_FFMPEG_PREFIX}/lib/lib${lib}.a")
        endforeach()
    else()
        pkg_check_modules(JT_CODECS REQUIRED IMPORTED_TARGET vorbisfile vorbisenc vorbis ogg
            libavformat libavcodec libswscale libswresample libavutil x264 miniupnpc)
    endif()
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_sources(JamtabaClassic PRIVATE "${VST3_SDK_ROOT}/public.sdk/source/main/linuxmain.cpp")
        target_link_libraries(JamtabaClassic PRIVATE "${PLUGIN_CORE_LIB}" sdk
            Qt5::Core Qt5::Gui Qt5::Network Qt5::WebSockets Qt5::Widgets Qt5::Concurrent
            Qt5::Multimedia Qt5::MultimediaWidgets ${JT_FFMPEG_LIBS} PkgConfig::JT_CODECS)
        target_link_options(JamtabaClassic PRIVATE -Wl,--no-undefined -Wl,--exclude-libs,ALL)
        add_executable(linux-host EXCLUDE_FROM_ALL ../../tests/auto/LinuxVst3/host.cpp)
        target_link_libraries(linux-host PRIVATE sdk X11 dl)
        return()
    endif()
    target_sources(JamtabaClassic PRIVATE "${VST3_SDK_ROOT}/public.sdk/source/main/macmain.cpp")
    smtg_target_set_bundle(JamtabaClassic BUNDLE_IDENTIFIER com.jamtaba.classic.vst3
        COMPANY_NAME "Jamtaba Classic")
    target_link_libraries(JamtabaClassic PRIVATE "${PLUGIN_CORE_LIB}" sdk
        Qt5::Core Qt5::Gui Qt5::Network Qt5::WebSockets Qt5::Widgets Qt5::Concurrent
        Qt5::Multimedia Qt5::MultimediaWidgets PkgConfig::JT_CODECS
        "-framework Cocoa" "-framework AudioToolbox" "-framework CoreMIDI"
        "-framework CoreAudio" "-framework IOKit" "-framework Carbon")
    return()
endif()
set(LEGACY_LIBS "${CMAKE_CURRENT_SOURCE_DIR}/../../libs/static/win64-msvc")
target_link_directories(JamtabaClassic PRIVATE "${LEGACY_LIBS}")
target_link_libraries(JamtabaClassic PRIVATE "${PLUGIN_CORE_LIB}" Qt5::Core Qt5::Gui Qt5::Network Qt5::WebSockets Qt5::Widgets Qt5::Concurrent Qt5::Multimedia Qt5::MultimediaWidgets sdk minimp3 vorbisfile vorbis ogg x264 avcodec avutil avformat swscale swresample stackwalker miniupnpc bcrypt winmm ole32 ws2_32 Advapi32 User32 IPHlpApi Secur32 Mfplat mfuuid D3D9 Mf Dxva2 Mfreadwrite evr Wtsapi32 wmcodecdspuuid)
# The final VST3 target owns static plugin imports, not the qmake archive.
if(WIN32 AND TARGET Qt5::DSServicePlugin)
    qt5_import_plugins(JamtabaClassic INCLUDE Qt5::DSServicePlugin)
endif()
if(WIN32 AND TARGET Qt5::QGifPlugin)
    qt5_import_plugins(JamtabaClassic INCLUDE Qt5::QGifPlugin)
endif()
target_link_options(JamtabaClassic PRIVATE "/NODEFAULTLIB:libcmt")

# Preserve release settings and emit symbols outside the installable bundle.
target_compile_options(JamtabaClassic PRIVATE /Z7)
set_target_properties(JamtabaClassic PROPERTIES
    PDB_OUTPUT_DIRECTORY_RELEASE "${CMAKE_BINARY_DIR}"
    PDB_NAME_RELEASE JamtabaClassic)
target_link_options(JamtabaClassic PRIVATE /DEBUG:FULL /INCREMENTAL:NO /OPT:REF /OPT:ICF
    "/MAP:${CMAKE_BINARY_DIR}/JamtabaClassic.map")

target_include_directories(JamtabaClassic PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../../libs/includes/vorbis" "${CMAKE_CURRENT_SOURCE_DIR}/../../libs/includes/ogg")
