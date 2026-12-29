QT += testlib concurrent
QT -= gui
CONFIG += testcase
CONFIG += c++14
TEMPLATE = app
TARGET = audio

INCLUDEPATH += .
INCLUDEPATH += ../../../src/Common
VPATH += ../../../src/Common

HEADERS += TestSamplesBuffer.h
HEADERS += TestLooper.h
HEADERS += audio/core/SamplesBuffer.h
HEADERS += audio/core/AudioPeak.h
HEADERS += looper/Looper.h

SOURCES += TestSamplesBuffer.cpp
SOURCES += TestLooper.cpp
SOURCES += audio/core/SamplesBuffer.cpp
SOURCES += audio/core/AudioPeak.cpp
SOURCES += looper/Looper.cpp
SOURCES += looper/LooperStates.cpp
SOURCES += looper/LooperLayer.cpp

SOURCES += test_Audio.cpp

# Loop persistence tests use the production file readers and encoders.
INCLUDEPATH += ../../../src/Common/minimp3
SOURCES += looper/LooperPersistence.cpp \
           audio/Resampler.cpp audio/SamplesBufferResampler.cpp \
           audio/Mp3Decoder.cpp minimp3/minimp3.c \
           audio/vorbis/VorbisEncoder.cpp audio/vorbis/VorbisDecoder.cpp \
           file/WaveFileWriter.cpp file/FileReaderFactory.cpp \
           file/Mp3FileReader.cpp file/WaveFileReader.cpp file/OggFileReader.cpp \
           log/logging.cpp
LIBS += -lvorbisfile -lvorbisenc -lvorbis -logg
