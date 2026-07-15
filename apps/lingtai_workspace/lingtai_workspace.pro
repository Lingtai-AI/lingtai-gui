QT += widgets network

CONFIG += c++11 release
TEMPLATE = app
TARGET = lingtai_workspace

SOURCES += \
    main.cpp \
    workspace.cpp \
    mainwindow.cpp

HEADERS += \
    workspace.h \
    mainwindow.h

QMAKE_CXXFLAGS += -Wall -Wextra -Wpedantic

