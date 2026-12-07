QT += core gui widgets qml quick quickcontrols2 dbus network concurrent

CONFIG += c++17 release link_pkgconfig
PKGCONFIG += tesseract lept libsecret-1
TARGET = askglass
TEMPLATE = app

# Layer-shell overlay on Wayland (Omarchy / Hyprland).
LIBS += -lLayerShellQtInterface
# EXPERIMENT object-detection (OpenCV). Drop these + detect.* to remove.
# (pkg-config opencv5 also drags in opencv_viz, whose VTK deps don't link here,
# so the core modules are listed explicitly.)
LIBS += -lopencv_saliency -lopencv_ximgproc -lopencv_geometry -lopencv_imgproc -lopencv_imgcodecs -lopencv_core
INCLUDEPATH += /usr/include /usr/include/opencv5

HEADERS += \
    src/backend.h \
    src/bridge.h \
    src/capture.h \
    src/detect.h \
    src/imagesearch.h \
    src/lasso.h \
    src/ocr.h \
    src/opencodeauth.h \
    src/provider.h \
    src/secrets.h \
    src/session.h \
    src/settingsstore.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/backend.cpp \
    src/bridge.cpp \
    src/capture.cpp \
    src/detect.cpp \
    src/imagesearch.cpp \
    src/lasso.cpp \
    src/ocr.cpp \
    src/opencodeauth.cpp \
    src/provider.cpp \
    src/secrets.cpp \
    src/session.cpp \
    src/settingsstore.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
