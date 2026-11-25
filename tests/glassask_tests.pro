QT += core gui network testlib
CONFIG += c++17 testcase
TARGET = glassask_tests
TEMPLATE = app

INCLUDEPATH += ../src

HEADERS += \
    ../src/bridge.h \
    ../src/lasso.h \
    ../src/provider.h \
    ../src/settingsstore.h \
    ../src/theme.h \
    ../src/translator.h

SOURCES += \
    glassask_tests.cpp \
    ../src/bridge.cpp \
    ../src/lasso.cpp \
    ../src/provider.cpp \
    ../src/settingsstore.cpp \
    ../src/theme.cpp \
    ../src/translator.cpp
