# Standalone QtCore-only GTest target; build out of tree with qmake and make.
TEMPLATE = app
TARGET = test_windowcoordinates
QT = core
CONFIG += console c++11
CONFIG -= app_bundle

INCLUDEPATH += $$PWD/../../src/utils
HEADERS += $$PWD/../../src/utils/windowcoordinatemapper.h
SOURCES += $$PWD/test_windowcoordinates.cpp \
           $$PWD/test_windowscreenmapper.cpp

LIBS += -lgtest_main -lgtest -lpthread

# Enable helper coverage with: qmake CONFIG+=coverage <path>/window_coordinates.pro
contains(CONFIG, coverage) {
    CONFIG -= release debug_and_release
    CONFIG += debug
    QMAKE_CXXFLAGS += --coverage -O0
    QMAKE_LFLAGS += --coverage
}
