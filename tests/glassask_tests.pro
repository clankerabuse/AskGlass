QT += core gui network testlib
CONFIG += c++17 testcase
TARGET = glassask_tests
TEMPLATE = app

INCLUDEPATH += ../src

# EXPERIMENT object-detection (OpenCV), mirrors glassask.pro.
INCLUDEPATH += /usr/include /usr/include/opencv5
LIBS += -lopencv_saliency -lopencv_ximgproc -lopencv_geometry -lopencv_imgproc -lopencv_imgcodecs -lopencv_core

HEADERS += \
    ../src/bridge.h \
    ../src/detect.h \
    ../src/lasso.h \
    ../src/provider.h \
    ../src/settingsstore.h \
    ../src/theme.h \
    ../src/translator.h

SOURCES += \
    glassask_tests.cpp \
    ../src/bridge.cpp \
    ../src/detect.cpp \
    ../src/lasso.cpp \
    ../src/provider.cpp \
    ../src/settingsstore.cpp \
    ../src/theme.cpp \
    ../src/translator.cpp
