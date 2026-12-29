TARGET = zeroXtermTests
TEMPLATE = app
CONFIG += console
include(../projects/base.pri)
QT += testlib
SOURCES += integration.cpp
SOURCES += $$files(../sources/login/*.cpp) $$files(../sources/workbench/*.cpp)
RESOURCES += ../resources/zeroXterm.qrc
