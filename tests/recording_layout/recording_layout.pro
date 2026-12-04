# Build out of tree; QtGui's QImage paint engine needs no display server.
TEMPLATE = app
TARGET = test_recordinglayout
QT = core gui
CONFIG += console c++11 testcase
CONFIG -= app_bundle

INCLUDEPATH += $$PWD/../../src/waylandrecord
HEADERS += $$PWD/../../src/waylandrecord/recordinglayout.h
SOURCES += $$PWD/test_recordinglayout.cpp
LIBS += -lgtest_main -lgtest -lpthread
