QT = core
TEMPLATE = app
CONFIG += console c++11
TARGET = StandaloneMix
DEFINES += JAMTABA_STANDALONE
SRC = $$PWD/../../../../src
INCLUDEPATH += $$SRC/Common
SOURCES += main.cpp \
    $$SRC/Standalone/audio/RoomMix.cpp \
    $$SRC/Common/audio/core/AudioPeak.cpp \
    $$SRC/Common/audio/core/SamplesBuffer.cpp
