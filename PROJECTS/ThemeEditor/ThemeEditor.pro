QT += widgets
CONFIG += c++14
CONFIG -= app_bundle
TEMPLATE = app
TARGET = Jamtaba2-ThemeEditor
include(ThemeEditor.pri)
SOURCES += $$PWD/../../src/ThemeEditor/ThemeEditorMain.cpp
