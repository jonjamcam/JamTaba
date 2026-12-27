COMMON = $$PWD/../../src/Common
INCLUDEPATH += $$COMMON $$COMMON/gui
SOURCES += $$COMMON/gui/ThemeLoader.cpp $$COMMON/gui/widgets/Slider.cpp
HEADERS += $$COMMON/gui/ThemeLoader.h $$COMMON/gui/widgets/Slider.h
RESOURCES += $$PWD/../../src/resources/editor.qrc
HEADERS += $$PWD/../../src/ThemeEditor/PreviewWidgets.h $$PWD/../../src/ThemeEditor/ThemeRules.h
