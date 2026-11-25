QT += core gui qml quick quickcontrols2 dbus network concurrent

CONFIG += c++17 release link_pkgconfig
PKGCONFIG += libsecret-1
TARGET = glassask
TEMPLATE = app

# Layer-shell overlay on Wayland (Omarchy / Hyprland).
LIBS += -lLayerShellQtInterface
INCLUDEPATH += /usr/include

HEADERS += \
    src/backend.h \
    src/bridge.h \
    src/capture.h \
    src/lasso.h \
    src/provider.h \
    src/secrets.h \
    src/settingsstore.h \
    src/theme.h \
    src/translator.h

SOURCES += \
    src/main.cpp \
    src/backend.cpp \
    src/bridge.cpp \
    src/capture.cpp \
    src/lasso.cpp \
    src/provider.cpp \
    src/secrets.cpp \
    src/settingsstore.cpp \
    src/theme.cpp \
    src/translator.cpp

RESOURCES += src/resources.qrc
