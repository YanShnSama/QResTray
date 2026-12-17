function(qres_add_unit_test target)
    add_executable(${target} ${target}.cpp)
    target_link_libraries(${target} PRIVATE QResCore Qt5::Test)
    qres_enable_warnings(${target})
    add_test(NAME ${target} COMMAND ${target})
    # 测试进程也需要 Qt DLL；ctest 在 Qt 的 bin 目录缺失时依然可以定位到。
    if(WIN32 AND Qt5_DIR)
        get_filename_component(_qt_bin_dir "${Qt5_DIR}/../../../bin" ABSOLUTE)
        set_tests_properties(${target} PROPERTIES ENVIRONMENT "PATH=${_qt_bin_dir};$ENV{PATH}")
    endif()
endfunction()

qres_add_unit_test(test_presetstore)
qres_add_unit_test(test_displaymanager)

# Widgets 界面测试在真实 Windows 平台上运行：Qt 5.15 的 offscreen 插件在
# QMessageBox 的字体/样式初始化上有崩溃问题，因此这里让对话框短暂显示并自动点击。
# 测试只触发“当前模式”和无操作恢复路径，不会修改显示模式。
add_executable(test_ui
    test_ui.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/../resources/resources.qrc
)
target_link_libraries(test_ui PRIVATE QResUi Qt5::Test)
qres_enable_warnings(test_ui)
add_test(NAME test_ui COMMAND test_ui)
if(WIN32 AND Qt5_DIR)
    get_filename_component(_qt_bin_dir "${Qt5_DIR}/../../../bin" ABSOLUTE)
    set_tests_properties(test_ui PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=windows;PATH=${_qt_bin_dir};$ENV{PATH}"
    )
endif()
set_tests_properties(test_ui PROPERTIES TIMEOUT 60)
