QT += widgets network

CONFIG += c++17
TARGET = chatclient

INCLUDEPATH += $$PWD/../common
DEPENDPATH += $$PWD/../common

SOURCES += \
    main.cpp \
    clientwindow.cpp

HEADERS += \
    clientwindow.h

FORMS += \
    clientwindow.ui

LIBS += -L$$OUT_PWD/../common -lcommon
PRE_TARGETDEPS += $$OUT_PWD/../common/libcommon.a
