QT += core gui network testlib
CONFIG += c++17 testcase link_pkgconfig
TARGET = glassask_tests
TEMPLATE = app

PKGCONFIG += libsecret-1 tesseract lept
# OpenCV modules listed explicitly: pkg-config opencv5 drags in opencv_viz (VTK).
INCLUDEPATH += ../src /usr/include /usr/include/opencv5

# EXPERIMENT object-detection (OpenCV), mirrors glassask.pro.
INCLUDEPATH += /usr/include /usr/include/opencv5
LIBS += -lopencv_saliency -lopencv_ximgproc -lopencv_geometry -lopencv_imgproc -lopencv_imgcodecs -lopencv_core

HEADERS += \
    ../src/bridge.h \
    ../src/detect.h \
    ../src/lasso.h \
    ../src/ocr.h \
    ../src/provider.h \
    ../src/session.h \
    ../src/settingsstore.h \
    ../src/theme.h \
    ../src/translator.h

SOURCES += \
    glassask_tests.cpp \
    ../src/bridge.cpp \
    ../src/detect.cpp \
    ../src/lasso.cpp \
    ../src/ocr.cpp \
    ../src/provider.cpp \
    ../src/session.cpp \
    ../src/settingsstore.cpp \
    ../src/theme.cpp \
    ../src/translator.cpp

LIBS += -lopencv_saliency -lopencv_ximgproc -lopencv_geometry -lopencv_imgproc -lopencv_imgcodecs -lopencv_core
