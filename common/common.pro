QT -= gui
QT += core

TEMPLATE = lib
CONFIG += staticlib c++17
TARGET = common

SOURCES += \
    common.cpp

HEADERS += \
    protocol.h
