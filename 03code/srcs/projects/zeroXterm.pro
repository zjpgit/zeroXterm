TARGET = zeroXterm
TEMPLATE = app
include(base.pri)
SOURCES += ../sources/main.cpp $$files(../sources/workbench/*.cpp) $$files(../sources/login/*.cpp)
HEADERS += $$files(../sources/workbench/*.h) $$files(../sources/login/*.h)
RESOURCES += ../resources/zeroXterm.qrc
