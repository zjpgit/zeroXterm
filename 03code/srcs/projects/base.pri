QT += core gui widgets network svg
CONFIG += c++17
CONFIG -= app_bundle debug_and_release
win32-msvc* {
    QMAKE_CXXFLAGS += /utf-8 /permissive-
}
ROOT = $$clean_path($$PWD/..)
DEPS = $$clean_path($$ROOT/../thirdparty)
CONFIG(debug, debug|release) {
    FLAVOR = Debug
} else {
    FLAVOR = Release
}
DESTDIR = $$ROOT/bin/x64/$$FLAVOR
equals(TARGET, zeroXtermTests): DESTDIR = $$ROOT/build/tests/bin
OBJECTS_DIR = $$ROOT/build/qmake/$$TARGET/$$FLAVOR
MOC_DIR = $$OBJECTS_DIR/moc
RCC_DIR = $$OBJECTS_DIR/rcc
UI_DIR = $$OBJECTS_DIR/ui
INCLUDEPATH += $$ROOT/sources $$DEPS/include
LIBS += -L$$DEPS/lib -llibssh2 -lws2_32
win32: LIBS += -luser32
CONFIG(debug, debug|release): LIBS += -lvtermd
else: LIBS += -lvterm
HEADERS += $$files($$ROOT/sources/common/*.h) $$files($$ROOT/sources/net/*.h) $$files($$ROOT/sources/widgets/*.h)
SOURCES += $$files($$ROOT/sources/common/*.cpp) $$files($$ROOT/sources/net/*.cpp) $$files($$ROOT/sources/widgets/*.cpp)
QMAKE_POST_LINK += $$QMAKE_COPY $$shell_quote($$shell_path($$DEPS/bin/libssh2.dll)) $$shell_quote($$shell_path($$DESTDIR/libssh2.dll))
TRANSLATIONS += $$ROOT/resources/translations/zeroXterm_zh_CN.ts $$ROOT/resources/translations/zeroXterm_en_US.ts
PRE_TARGETDEPS += $$TRANSLATIONS
LANGDIR = $$shell_quote($$shell_path($$DESTDIR/translations))
QMAKE_POST_LINK += $$escape_expand(\\n\\t) if not exist $$LANGDIR mkdir $$LANGDIR
for(ts, TRANSLATIONS) {
    qm = $$basename(ts)
    qm ~= s/\\.ts$/.qm/
    QMAKE_POST_LINK += $$escape_expand(\\n\\t) $$shell_quote($$shell_path($$[QT_INSTALL_BINS]/lrelease.exe)) $$shell_quote($$shell_path($$ts)) -qm $$shell_quote($$shell_path($$DESTDIR/translations/$$qm))
}
QMAKE_POST_LINK += $$escape_expand(\\n\\t) $$QMAKE_COPY $$shell_quote($$shell_path($$[QT_INSTALL_TRANSLATIONS]/qt_zh_CN.qm)) $$LANGDIR
