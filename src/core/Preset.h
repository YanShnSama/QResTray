#pragma once

#include <QString>
#include <QtGlobal>

// 预设字段的合法范围。界面控件、JSON 读取和保存前校验共用这一组限制，
// 避免出现界面允许保存、加载时却被判定为非法的情况。
namespace PresetLimits {
inline constexpr int MinWidth = 320;
inline constexpr int MaxWidth = 16384;
inline constexpr int MinHeight = 240;
inline constexpr int MaxHeight = 16384;
inline constexpr int MinRefreshRate = 1;
inline constexpr int MaxRefreshRate = 1000;
inline constexpr int MaxDisplayIndex = 63;
inline constexpr int MaxNameLength = 60;
inline constexpr int MaxDeviceNameLength = 128;
} // namespace PresetLimits

// 把“宽、高、刷新率”格式化为界面统一使用的文字。
// 注意：这里的刷新率是 EnumDisplaySettingsEx 枚举出的精确数值，
// 不做 59/60 Hz 的自动合并，确保和 QRes 的精确匹配逻辑一致。
QString formatDisplayMode(int width, int height, int refreshRate);

// 用户创建的一条分辨率预设。
//
// displayIndex 是从 0 开始的屏幕序号，对应界面中的“显示器 1、2、3…”。
// deviceName 是 Windows 的设备名（例如 \\.\DISPLAY1），界面新建的预设一定会写入它。
// 旧版/手写 JSON 可以省略 deviceName，此时只按 displayIndex 查找目标显示器。
struct Preset {
    QString id;              // UUID，用于在菜单和管理对话框中稳定定位预设
    QString name;            // 菜单里显示的名称
    int displayIndex = 0;    // 0 起始的屏幕序号
    QString deviceName;      // 可选的稳定设备名；非空时优先按设备名匹配
    int width = 0;           // 横向像素数
    int height = 0;          // 纵向像素数
    int refreshRate = 0;     // 刷新率（Hz）

    bool isValid() const;
    QString modeText() const { return formatDisplayMode(width, height, refreshRate); }
};

// 某台显示器的“恢复默认分辨率”目标。
//
// 恢复点在程序首次识别到这台显示器时，由当时正在使用的模式自动生成；
// 之后一直保存在 JSON 中，不会因为用户切换预设而被覆盖。
// 它按 deviceName 关联显示器，displayIndex 仅用于界面展示和索引。
struct RestorePoint {
    QString deviceName;      // 例如 \\.\DISPLAY1
    int displayIndex = 0;    // 最近一次枚举时该显示器的 0 起始序号
    int width = 0;
    int height = 0;
    int refreshRate = 0;

    bool isValid() const;
    QString modeText() const { return formatDisplayMode(width, height, refreshRate); }
};

// 用户可以调整的交互偏好，保存在同一份 qres-presets.json 的 settings 对象中。
// 两个字段都默认开启，旧配置文件没有 settings 字段时保持原有行为。
struct AppSettings {
    bool confirmBeforeSwitch = true; // 切换/恢复前是否弹出确认框
    bool showNotifications = true;   // 是否显示 QSystemTrayIcon 托盘气泡

    bool operator==(const AppSettings &other) const
    {
        return confirmBeforeSwitch == other.confirmBeforeSwitch
            && showNotifications == other.showNotifications;
    }
    bool operator!=(const AppSettings &other) const { return !(*this == other); }
};
