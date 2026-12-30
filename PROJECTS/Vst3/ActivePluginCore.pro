include(../Jamtaba-common.pri)
TEMPLATE = lib
TARGET = JamTabaPluginCore
CONFIG += staticlib
CONFIG -= shared
CONFIG -= app_bundle
INCLUDEPATH += $$SOURCE_PATH/Plugins
HEADERS += $$SOURCE_PATH/Plugins/JamTabaPlugin.h
HEADERS += $$SOURCE_PATH/Plugins/MainControllerPlugin.h
HEADERS += $$SOURCE_PATH/Plugins/NinjamControllerPlugin.h
SOURCES += $$SOURCE_PATH/Plugins/JamTabaPlugin.cpp
SOURCES += $$SOURCE_PATH/Plugins/MainControllerPlugin.cpp
SOURCES += $$SOURCE_PATH/Plugins/NinjamControllerPlugin.cpp
SOURCES += $$SOURCE_PATH/Plugins/ConfiguratorPlugin.cpp
!jt_au {
    DEFINES += JT_VST3_DEFER_DIRECTORY
    SOURCES += active_bridge.cpp host_configuration.cpp
    macx:OBJECTIVE_SOURCES += mac_view.mm
}
win32 {
    DEFINES += _CRT_SECURE_NO_WARNINGS
    QTPLUGIN += dsengine
    LIBS_PATH = static/win64-msvc
    LIBS += -lwinmm -lole32 -lws2_32 -lAdvapi32 -lUser32
    LIBS += -L$$PWD/../../libs/$$LIBS_PATH -lminimp3 -lvorbisfile -lvorbis -logg -lx264 -lavcodec -lavutil -lavformat -lswscale -lswresample -lstackwalker -lminiupnpc

    LIBS += -lIPHlpApi # used by miniupnp lib
    LIBS += -lSecur32   # used by libx264
    LIBS += -lMfplat
    LIBS += -lmfuuid
    LIBS += -lD3D9
    LIBS += -lMf
    LIBS += -lDxva2
    LIBS += -lMfreadwrite
    LIBS += -levr
    LIBS += -lWtsapi32
    LIBS += -lwmcodecdspuuid




    QMAKE_LFLAGS += /NODEFAULTLIB:libcmt
}

# Static libraries require explicit resource compilation in qmake.
CONFIG += staticlib create_prl
CONFIG -= resources_big

HEADERS += $$SOURCE_PATH/Plugins/MainWindowPlugin.h
SOURCES += $$SOURCE_PATH/Plugins/MainWindowPlugin.cpp
HEADERS += $$SOURCE_PATH/Plugins/NinjamRoomWindowPlugin.h
SOURCES += $$SOURCE_PATH/Plugins/NinjamRoomWindowPlugin.cpp
HEADERS += $$SOURCE_PATH/Plugins/PreferencesDialogPlugin.h
SOURCES += $$SOURCE_PATH/Plugins/PreferencesDialogPlugin.cpp
HEADERS += $$SOURCE_PATH/Plugins/TopLevelTextEditorModifier.h
SOURCES += $$SOURCE_PATH/Plugins/TopLevelTextEditorModifier.cpp
win32:SOURCES += $$SOURCE_PATH/Common/midi/WindowsMidiClock.cpp

linux|macx {
    macx:include(../mac-standalone.pri)
    linux {
        CONFIG += c++17
        QMAKE_CFLAGS += -fPIC
        QMAKE_CXXFLAGS += -fPIC
    }
    CONFIG += link_pkgconfig precompile_header
    PRECOMPILED_HEADER = $$SOURCE_PATH/Common/PreCompiledHeaders.h
    PKGCONFIG += vorbisfile vorbisenc vorbis ogg libavformat libavcodec libswscale libswresample libavutil x264 miniupnpc
    INCLUDEPATH += $$system(pkg-config --variable=includedir miniupnpc)/miniupnpc
    INCLUDEPATH = $$SOURCE_PATH/Common/minimp3 $$INCLUDEPATH
    SOURCES += $$SOURCE_PATH/Common/minimp3/minimp3.c
    RESOURCES =
    jt_au {
        TARGET = CocoaJamTabaView
        CONFIG -= staticlib static lib_bundle create_prl
        CONFIG += shared plugin
        RESOURCES = $$SOURCE_PATH/resources/jamtaba.qrc
        AU_DIR = $$SOURCE_PATH/Plugins/AU
        AU_SDK = $$ROOT_PATH/AU_SDK
        INCLUDEPATH += $$PWD/../AUPlugin $$PWD/../mac $$SOURCE_PATH/Common/log \
            $$AU_DIR/AUSource $$AU_DIR/CocoaUI $$AU_SDK/PublicUtility \
            $$AU_SDK/AUPublic/AUBase $$AU_SDK/AUPublic/OtherBases $$AU_SDK/AUPublic/Utility
        OBJECTIVE_SOURCES += $$AU_DIR/CocoaUI/JamTabaAUPlugin.mm $$AU_DIR/CocoaUI/JamTaba_UIView.mm $$AU_DIR/CocoaUI/JamTaba_ViewFactory.mm
        LIBS += -framework Cocoa -framework AudioToolbox -framework AudioUnit -framework CoreAudio -framework CoreMIDI -framework Carbon -framework IOKit
    }
}
