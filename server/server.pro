QT += widgets network

CONFIG += c++17
TARGET = chatserver

INCLUDEPATH += $$PWD/../common
DEPENDPATH += $$PWD/../common

SOURCES += \
    main.cpp \
    chatserver.cpp \
    clientsession.cpp \
    serverwindow.cpp

HEADERS += \
    chatserver.h \
    clientsession.h \
    serverwindow.h

FORMS += \
    serverwindow.ui

LIBS += -L$$OUT_PWD/../common -lcommon
PRE_TARGETDEPS += $$OUT_PWD/../common/libcommon.a
