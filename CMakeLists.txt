cmake_minimum_required(VERSION 3.16)

project(QResTray VERSION 1.0.0 LANGUAGES CXX)

if(NOT WIN32)
    message(FATAL_ERROR "QRes Tray 只支持 Windows；本工程不提供 macOS/Linux 实现。")
endif()

enable_language(RC)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(NOT CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endif()

find_package(Qt5 5.15 REQUIRED COMPONENTS Core Gui Widgets)

# ---------------------------------------------------------------------------
# 可测试的显示核心：不依赖 Widgets，测试程序直接复用同一份实现。
# ---------------------------------------------------------------------------
add_library(QResCore STATIC
    src/core/Preset.h
    src/core/Preset.cpp
    src/core/PresetStore.h
    src/core/PresetStore.cpp
    src/core/DisplayManager.h
    src/core/DisplayManager.cpp
)
target_include_directories(QResCore PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(QResCore PUBLIC Qt5::Core)

function(qres_enable_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /utf-8 /W3)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -finput-charset=UTF-8)
    endif()
endfunction()

qres_enable_warnings(QResCore)

# ---------------------------------------------------------------------------
# Qt Widgets 界面层：托盘入口与两个预设对话框。
# 单独做成静态库，让界面测试可以复用同一份代码。
# ---------------------------------------------------------------------------
add_library(QResUi STATIC
    src/ui/TrayApp.h
    src/ui/TrayApp.cpp
    src/ui/PresetEditDialog.h
    src/ui/PresetEditDialog.cpp
    src/ui/PresetManagerDialog.h
    src/ui/PresetManagerDialog.cpp
    src/ui/SettingsDialog.h
    src/ui/SettingsDialog.cpp
    src/ui/Theme.h
    src/ui/Theme.cpp
    src/ui/ToggleSwitch.h
    src/ui/ToggleSwitch.cpp
)
target_include_directories(QResUi PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(QResUi PUBLIC QResCore Qt5::Widgets dwmapi)
qres_enable_warnings(QResUi)

# ---------------------------------------------------------------------------
# 托盘程序（GUI 子系统，无控制台窗口）
# ---------------------------------------------------------------------------
add_executable(QResTray WIN32
    src/main.cpp
    resources/resources.qrc
    resources/app.rc
)
target_include_directories(QResTray PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(QResTray PRIVATE QResUi Qt5::Widgets)
target_compile_definitions(QResTray PRIVATE QRES_TRAY_VERSION="${PROJECT_VERSION}")
qres_enable_warnings(QResTray)

# 默认使用共享 Qt，配套 windeployqt 生成绿色目录/压缩包。
# 如果本机另外编译了静态 Qt5（msvc2019_64 安装包本身只有导入库），可打开此项：
#   cmake -DQRES_STATIC_QT=ON ...
# 同时链接平台插件和 Windows Vista 风格插件，产物才是不依赖 Qt DLL 的单个 exe。
option(QRES_STATIC_QT "链接静态 Qt5，生成真正的单文件 exe" OFF)
if(QRES_STATIC_QT)
    target_compile_definitions(QResTray PRIVATE QT_STATIC)
    target_link_libraries(QResTray PRIVATE
        Qt5::QWindowsIntegrationPlugin
        Qt5::QWindowsVistaStylePlugin
    )
endif()

install(TARGETS QResTray RUNTIME DESTINATION .)

# ---------------------------------------------------------------------------
# 单元测试：只验证不会改动当前显示模式的安全路径。
# ---------------------------------------------------------------------------
include(CTest)
if(BUILD_TESTING)
    find_package(Qt5 5.15 REQUIRED COMPONENTS Test)
    add_subdirectory(tests)
endif()
