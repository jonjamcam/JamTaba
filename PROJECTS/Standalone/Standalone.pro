TARGET = Jamtaba2
DEFINES += JAMTABA_STANDALONE
TEMPLATE = app

include(../Jamtaba-common.pri)
win32:static: QTPLUGIN += qgif

VPATH += $$SOURCE_PATH
VPATH += $$SOURCE_PATH/Standalone

INCLUDEPATH += $$SOURCE_PATH/Libs
INCLUDEPATH += $$SOURCE_PATH/Libs/RtMidi

INCLUDEPATH += $$ROOT_PATH/libs/includes/portaudio
INCLUDEPATH += $$ROOT_PATH/libs/includes/rtmidi

INCLUDEPATH += $$SOURCE_PATH/Standalone

INCLUDEPATH += $$SOURCE_PATH/Standalone/gui

INCLUDEPATH += $$VST_SDK_PATH/VST2_SDK/pluginterfaces/vst2.x

HEADERS += MainControllerStandalone.h
HEADERS += gui/MainWindowStandalone.h
HEADERS += gui/PreferencesDialogStandalone.h
HEADERS += gui/LocalTrackViewStandalone.h
HEADERS += gui/LocalTrackGroupViewStandalone.h
HEADERS += gui/ScanFolderPanel.h
HEADERS += gui/FxPanel.h
HEADERS += gui/FxPanelItem.h
HEADERS += gui/MidiToolsDialog.h
HEADERS += gui/CrashReportDialog.h

HEADERS += audio/PortAudioDriver.h
HEADERS += audio/Host.h
HEADERS += midi/RtMidiDriver.h
HEADERS += vst/VstPlugin.h
HEADERS += vst/VstHost.h
HEADERS += vst/VstLoader.h
HEADERS += PluginFinder.h
HEADERS += vst/VstPluginFinder.h
HEADERS += vst/Utils.h
HEADERS += Libs/SingleApplication/singleapplication.h
HEADERS += Libs/RtMidi/RtMidi.h

mac:HEADERS += AU/AudioUnitHost.h
mac:HEADERS += AU/AudioUnitPlugin.h

SOURCES += main.cpp
SOURCES += MainControllerStandalone.cpp
SOURCES += ConfiguratorStandalone.cpp
SOURCES += gui/MainWindowStandalone.cpp
SOURCES += gui/PreferencesDialogStandalone.cpp
SOURCES += gui/LocalTrackViewStandalone.cpp
SOURCES += gui/LocalTrackGroupViewStandalone.cpp
SOURCES += gui/ScanFolderPanel.cpp
SOURCES += gui/FxPanel.cpp
SOURCES += gui/FxPanelItem.cpp
SOURCES += gui/MidiToolsDialog.cpp
SOURCES += midi/RtMidiDriver.cpp
SOURCES += vst/VstPlugin.cpp
SOURCES += vst/VstHost.cpp
SOURCES += PluginFinder.cpp
SOURCES += vst/VstPluginFinder.cpp
SOURCES += vst/Utils.cpp
SOURCES += vst/VstLoader.cpp
SOURCES += Libs/SingleApplication/singleapplication.cpp
SOURCES += Libs/RtMidi/RtMidi.cpp
SOURCES += audio/PortAudioDriver.cpp
SOURCES += gui/CrashReportDialog.cpp

mac:SOURCES += AU/AudioUnitHost.cpp
mac:SOURCES += AU/AudioUnitPluginFinder.cpp


FORMS += gui/MidiToolsDialog.ui
FORMS += gui/CrashReportDialog.ui

#conditional sources to different platforms
win32{
    SOURCES += audio/WindowsPortAudioDriver.cpp
    SOURCES += vst/WindowsVstPluginChecker.cpp
}
macx{

    include(../mac-standalone.pri)
    QMAKE_INFO_PLIST = $$PWD/mac/Info.plist
    INCLUDEPATH += $$PWD/compat
    INCLUDEPATH = $$SOURCE_PATH/Common/minimp3 $$INCLUDEPATH
    SOURCES += $$SOURCE_PATH/Common/minimp3/minimp3.c audio/MacPortAudioDriver.cpp
    OBJECTIVE_SOURCES += vst/MacVstPluginChecker.mm AU/AudioUnitPlugin.mm
}
linux{
    SOURCES += audio/LinuxPortAudioDriver.cpp
    SOURCES += vst/LinuxVstPluginChecker.cpp
}


win32{

    #supressing warning about missing .pdb files
    QMAKE_LFLAGS += /ignore:4099

    !contains(QMAKE_TARGET.arch, x86_64) {
        #message("msvc x86 build") ## Windows x86 (32bit) specific build here
        LIBS_PATH = "static/win32-msvc"

        #after a lot or research Ezee found this userfull link explaining how compile to be compatible with Windows XP: http://www.tripleboot.org/?p=423
        QMAKE_LFLAGS_WINDOWS = /SUBSYSTEM:WINDOWS,5.01
    } else {
        #message("msvc x86_64 build") ## Windows x64 (64bit) specific build here
        LIBS_PATH = "static/win64-msvc"
    }

    CONFIG(release, debug|release): LIBS += -L$$PWD/../../libs/$$LIBS_PATH -lportaudio
    else:CONFIG(debug, debug|release): LIBS += -L$$PWD/../../libs/$$LIBS_PATH/ -lportaudiod

    LIBS += -L$$PWD/../../libs/$$LIBS_PATH -lminimp3 -lvorbisfile -lvorbis -logg -lx264 -lavcodec -lavutil -lavformat -lswscale -lswresample -lstackwalker -lminiupnpc

    CONFIG(release, debug|release) {
        #ltcg - http://blogs.msdn.com/b/vcblog/archive/2009/02/24/quick-tips-on-using-whole-program-optimization.aspx
        QMAKE_CXXFLAGS_RELEASE +=  -GL -Gy -Gw
        QMAKE_LFLAGS_RELEASE += /LTCG
    }

    LIBS += -lwinmm -lole32 -lws2_32 -lAdvapi32 -lUser32 -lPsapi
    LIBS += -lIPHlpApi # used by miniupnp lib
    LIBS += -lSecur32   # used by libx264

    #performance monitor lib
    QMAKE_CXXFLAGS += -DPSAPI_VERSION=1

    RC_FILE = ../Jamtaba2.rc #windows icon

    QMAKE_LFLAGS += "/NODEFAULTLIB:libcmt"
}

macx{
    MAC_DEPS = $$(JAMTABA_MAC_DEPS)
    isEmpty(MAC_DEPS) {
        MAC_LIBDIR = $$ROOT_PATH/libs/static/mac64
    } else {
        INCLUDEPATH = $$quote($$MAC_DEPS/include) $$quote($$MAC_DEPS/include/miniupnpc) $$INCLUDEPATH
        MAC_LIBDIR = $$MAC_DEPS/lib
    }
    !jt_system_deps:for(lib, MAC_ARCHIVES): LIBS += $$quote($$MAC_LIBDIR/lib$${lib}.a)
    LIBS += -lz -liconv
    LIBS += -framework IOKit
    LIBS += -framework CoreAudio
    LIBS += -framework CoreMIDI
    LIBS += -framework AudioToolbox
    LIBS += -framework AudioUnit
    LIBS += -framework CoreServices
    LIBS += -framework Carbon
    LIBS += -framework Cocoa

    #mac osx doc icon
    ICON = ../Jamtaba.icns
}

linux:include(linux/standalone.pri)
win32:SOURCES += $$SOURCE_PATH/Common/midi/WindowsMidiClock.cpp
SOURCES += $$SOURCE_PATH/Standalone/audio/RoomMix.cpp

unix:jt_system_deps {
    CONFIG += precompile_header
    PRECOMPILED_HEADER = $$SOURCE_PATH/Common/PreCompiledHeaders.h
    CONFIG += link_pkgconfig
    PKGCONFIG += portaudio-2.0 vorbisfile vorbisenc vorbis ogg libavformat libavcodec libswscale libswresample libavutil x264 miniupnpc
    INCLUDEPATH += $$system(pkg-config --variable=includedir miniupnpc)/miniupnpc
}

!isEmpty(VST3_HOST_SDK) {
    !macx:!contains(QT_ARCH, x86_64):error(VST3 host requires x86_64 or Universal macOS)
    macx:LIBS += -framework CoreFoundation
    linux:LIBS += -ldl
    INCLUDEPATH += $$VST3_HOST_SDK
    DEFINES += JT_VST3_HOST
    HEADERS += vst/Vst3Host.h vst/Vst3Plugin.h vst/Vst3Catalog.h
    SOURCES += vst/Vst3Plugin.cpp
}
