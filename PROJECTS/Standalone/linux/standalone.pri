CONFIG += c++17
# QT_ARCH describes the target Qt kit, including in a shadow build.
contains(QT_ARCH, x86_64) {
    INCLUDEPATH = $$PWD/../compat $$INCLUDEPATH
    JT_LINUX_LIBDIR = $$ROOT_PATH/libs/static/linux64
} else:contains(QT_ARCH, i386) {
    # The bundled legacy VST host declarations are 64-bit only.
    JT_LINUX_LIBDIR = $$ROOT_PATH/libs/static/linux32
} else {
    error(Unsupported Linux standalone target: $$QT_ARCH)
}

INCLUDEPATH = $$SOURCE_PATH/Common/minimp3 $$INCLUDEPATH
SOURCES += $$SOURCE_PATH/Common/minimp3/minimp3.c

# An optional staged prefix keeps the headers and static archives together.
JT_PREFIX = $$(JAMTABA_LINUX_DEPS)
!isEmpty(JT_PREFIX) {
    INCLUDEPATH = $$quote($$JT_PREFIX/include) $$quote($$JT_PREFIX/include/miniupnpc) $$INCLUDEPATH
    JT_LINUX_LIBDIR = $$JT_PREFIX/lib
}

# Static archives must follow their consumers for GNU ld.
JT_ARCHIVES = portaudio vorbisfile vorbisenc vorbis ogg avformat avcodec swscale swresample avutil x264 miniupnpc
!jt_system_deps:for(name, JT_ARCHIVES) {
    archive = $$quote($$JT_LINUX_LIBDIR/lib$${name}.a)
    !exists($$archive): error(Missing Linux dependency $$archive)
    LIBS += $$archive
}
LIBS += -lasound -ldl -lz -lm -pthread
