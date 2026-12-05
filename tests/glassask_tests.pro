QT += core gui testlib
QT += quick concurrent
CONFIG += c++17 testcase link_pkgconfig
TARGET = glassask_tests
TEMPLATE = app

PKGCONFIG += tesseract lept
# OpenCV modules listed explicitly: pkg-config opencv5 drags in opencv_viz (VTK).
INCLUDEPATH += ../src /usr/include /usr/include/opencv5

# EXPERIMENT object-detection (OpenCV), mirrors glassask.pro.
INCLUDEPATH += /usr/include /usr/include/opencv5
LIBS += -lopencv_saliency -lopencv_ximgproc -lopencv_geometry -lopencv_imgproc -lopencv_imgcodecs -lopencv_core
# Layer-shell overlay on Wayland, mirrors glassask.pro (backend.cpp needs it).
LIBS += -lLayerShellQtInterface

HEADERS += \
    ../src/backend.h \
    ../src/capture.h \
    ../src/detect.h \
    ../src/imagesearch.h \
    ../src/lasso.h \
    ../src/ocr.h \
    ../src/session.h \
    ../src/theme.h \
    ../src/translator.h

SOURCES += \
    glassask_tests.cpp \
    ../src/backend.cpp \
    ../src/capture.cpp \
    ../src/detect.cpp \
    ../src/imagesearch.cpp \
    ../src/lasso.cpp \
    ../src/ocr.cpp \
    ../src/session.cpp \
    ../src/theme.cpp \
    ../src/translator.cpp

LIBS += -lopencv_saliency -lopencv_ximgproc -lopencv_geometry -lopencv_imgproc -lopencv_imgcodecs -lopencv_core
