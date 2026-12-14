# In-process test app for the Oxygen theme's speed display (label, bar, window title).
# Same source set as the window_close test. See speed_display_test.cpp and cases/oxygen_speed_display.py.
QT       += core gui widgets xml testlib
CONFIG   += console c++17 nodebug
CONFIG   -= app_bundle
TEMPLATE  = app
TARGET    = speed_display_test
DEFINES  += _FILE_OFFSET_BITS=64 UNICODE _UNICODE _LARGE_FILE_SOURCE=1

SRCROOT = $$PWD/../../../../..
OXY     = $$SRCROOT/plugins/Themes/Oxygen
INCLUDEPATH += $$OXY $$SRCROOT $$SRCROOT/interface

HEADERS += $$OXY/interface.h $$OXY/ThemesFactory.h $$OXY/TransferModel.h \
    $$OXY/StructEnumDefinition.h $$OXY/DebugEngineMacro.h $$OXY/Environment.h \
    $$OXY/OxygenVariable.h \
    $$SRCROOT/interface/PluginInterface_Themes.h $$SRCROOT/interface/FacilityInterface.h \
    $$SRCROOT/interface/OptionInterface.h $$SRCROOT/interface/PathTreeStr.h \
    $$SRCROOT/cpp11addition.h

SOURCES += $$PWD/speed_display_test.cpp \
    $$OXY/interface.cpp $$OXY/ThemesFactory.cpp $$OXY/TransferModel.cpp \
    $$SRCROOT/interface/PathTreeStr.cpp \
    $$SRCROOT/cpp11addition.cpp $$SRCROOT/cpp11additionstringtointcpp.cpp

FORMS += $$OXY/interface.ui $$OXY/themesOptions.ui

RESOURCES += $$OXY/interfaceResources.qrc \
    $$OXY/interfaceResources_unix.qrc $$OXY/interfaceResources_windows.qrc

# Same warning set as other-pro/ultracopier-core.pro.
QMAKE_CXXFLAGS += -Wall -Wextra -Wconversion
