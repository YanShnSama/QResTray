# 可选的 Qt Creator / qmake 工程文件。
# CMake 是主构建方式（包含单元测试、界面测试、静态 Qt 选项和绿色打包脚本）；
# 这个 .pro 只构建托盘程序本体，方便只装了 Qt Creator + qmake 的环境打开。

QT += core gui widgets
TEMPLATE = app
TARGET = QResTray
CONFIG += c++17
CONFIG -= app_bundle

DESTDIR = $$OUT_PWD/bin
OBJECTS_DIR = $$OUT_PWD/obj
MOC_DIR = $$OUT_PWD/moc
RCC_DIR = $$OUT_PWD/rcc
INCLUDEPATH += $$PWD/src
DEPENDPATH += $$PWD/src
LIBS += -luser32 -ldwmapi

HEADERS += \
    src/core/DisplayManager.h \
    src/core/Preset.h \
    src/core/PresetStore.h \
    src/ui/PresetEditDialog.h \
    src/ui/PresetManagerDialog.h \
    src/ui/SettingsDialog.h \
    src/ui/Theme.h \
    src/ui/ToggleSwitch.h \
    src/ui/TrayApp.h

SOURCES += \
    src/main.cpp \
    src/core/DisplayManager.cpp \
    src/core/Preset.cpp \
    src/core/PresetStore.cpp \
    src/ui/PresetEditDialog.cpp \
    src/ui/PresetManagerDialog.cpp \
    src/ui/SettingsDialog.cpp \
    src/ui/Theme.cpp \
    src/ui/ToggleSwitch.cpp \
    src/ui/TrayApp.cpp

RESOURCES += resources/resources.qrc
RC_FILE = resources/app.rc

# 源码全部为 UTF-8，必须告诉 MSVC 按 UTF-8 读取中文注释和字符串。
msvc: QMAKE_CXXFLAGS += /utf-8
win32: CONFIG += windows
