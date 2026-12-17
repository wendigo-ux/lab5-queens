TEMPLATE = app
CONFIG += console
CONFIG -= app_bundle
CONFIG -= qt
CONFIG += c11

gcc|clang {
    QMAKE_CFLAGS += -Wall -Wextra -Wpedantic
}

msvc {
    QMAKE_CFLAGS += /W4
}

SOURCES += \
    main.c