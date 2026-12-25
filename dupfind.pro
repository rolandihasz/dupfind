#--------------------------------------------------------------
#  DupFind — BLAKE3-powered duplicate file & folder finder
#  Qt 6 (Widgets) • C++20 (bump to c++23 on GCC/Clang if desired)
#  Open this file in Qt Creator and build.
#--------------------------------------------------------------

QT += widgets
CONFIG += c++20
TARGET   = dupfind
TEMPLATE = app

# --- Vendored BLAKE3 ---------------------------------------------------------
# We compile the *portable* reference configuration (upstream
# BLAKE3_SIMD_TYPE = "none"): blake3.c + blake3_dispatch.c +
# blake3_portable.c only. No per-file SIMD flags are required, so the
# project builds cleanly with MSVC, MinGW-w64, GCC and Clang on both
# Windows and Debian-based Linux. Hashing is I/O-bound at terabyte
# scale anyway, so the portable path is the right trade-off.
BLAKE3_DIR = $$PWD/third_party/blake3
INCLUDEPATH += $$BLAKE3_DIR

DEFINES += BLAKE3_NO_SSE2 BLAKE3_NO_SSE41 BLAKE3_NO_AVX2 \
           BLAKE3_NO_AVX512 BLAKE3_USE_NEON=0

SOURCES += \
    $$PWD/src/main.cpp \
    $$PWD/src/blake3util.cpp \
    $$PWD/src/scanner.cpp \
    $$PWD/src/resultmodel.cpp \
    $$PWD/src/deleter.cpp \
    $$PWD/src/optionsdialog.cpp \
    $$PWD/src/theme.cpp \
    $$PWD/src/exporter.cpp \
    $$PWD/src/mainwindow.cpp \
    $$BLAKE3_DIR/blake3.c \
    $$BLAKE3_DIR/blake3_dispatch.c \
    $$BLAKE3_DIR/blake3_portable.c

HEADERS += \
    $$PWD/src/types.h \
    $$PWD/src/blake3util.h \
    $$PWD/src/scanner.h \
    $$PWD/src/resultmodel.h \
    $$PWD/src/deleter.h \
    $$PWD/src/optionsdialog.h \
    $$PWD/src/theme.h \
    $$PWD/src/exporter.h \
    $$PWD/src/mainwindow.h \
    $$BLAKE3_DIR/blake3.h \
    $$BLAKE3_DIR/blake3_impl.h

# Windows: SHFileOperation (Recycle Bin) lives in shell32.
win32: LIBS += -lshell32