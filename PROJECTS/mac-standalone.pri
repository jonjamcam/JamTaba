# One native architecture per build, shared by the app and both scanners.
CONFIG += c++17
isEmpty(JT_MAC_TARGET): JT_MAC_TARGET = 11.0
QMAKE_MACOSX_DEPLOYMENT_TARGET = $$JT_MAC_TARGET
MAC_ARCHIVES = portaudio vorbisfile vorbisenc vorbis ogg avformat avcodec swscale swresample avutil x264 miniupnpc
