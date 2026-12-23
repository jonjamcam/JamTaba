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
SOURCES += active_bridge.cpp
SOURCES += host_configuration.cpp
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
