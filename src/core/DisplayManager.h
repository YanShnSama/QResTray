#pragma once

#include "Preset.h"

#include <QList>
#include <QPoint>
#include <QString>
#include <QtGlobal>

// 当前连接到 Windows 桌面的一台显示器（显示适配器输出）。
struct DisplayInfo {
    int index = 0;            // 0 起始的连续序号，只统计已连接到桌面的显示设备
    QString deviceName;       // Win32 设备名，例如 \\.\DISPLAY1
    QString adapterName;      // 适配器名称
    QString monitorName;      // 显示器名称；无法取得时回退为适配器名称
    bool primary = false;     // 是否为主显示器
    QPoint position;          // 当前桌面坐标
    int width = 0;
    int height = 0;
    int refreshRate = 0;
    int bitsPerPixel = 0;     // 当前色深；用户预设不保存色深，切换时沿用当前值

    // “显示器 1（主显示器）”这样的界面标签。
    QString label() const;
    QString modeText() const { return formatDisplayMode(width, height, refreshRate); }
};

// EnumDisplaySettingsEx 枚举出的一个显示模式。
struct DisplayMode {
    int width = 0;
    int height = 0;
    int refreshRate = 0;
    int bitsPerPixel = 0;
};

enum class SwitchError {
    None,
    DisplayNotFound,   // 预设指向的显示器当前没有连接到桌面
    ModeNotSupported,  // 枚举不到模式，或驱动以 DISP_CHANGE_BADMODE 拒绝
    ChangeFailed       // 其他 ChangeDisplaySettingsEx 失败
};

// 一次切换请求。width/height/refreshRate 是预设里的目标模式。
// deviceName 非空时必须精确匹配该设备；为空时按 fallbackDisplayIndex 查找。
struct ModeRequest {
    QString deviceName;
    int fallbackDisplayIndex = -1;
    int width = 0;
    int height = 0;
    int refreshRate = 0;
};

struct SwitchResult {
    bool ok = false;
    SwitchError error = SwitchError::None;
    bool alreadyCurrent = false; // 成功且无需调用 ChangeDisplaySettingsEx
    qint32 systemCode = 0;       // ChangeDisplaySettingsEx 的原始返回值
    quint32 win32Error = 0;      // 失败时 GetLastError() 的值，0 表示系统未提供附加信息
    int displayIndex = -1;
    QString deviceName;
    int width = 0;
    int height = 0;
    int refreshRate = 0;
    QString message;             // 面向用户的中文原因/结果
};

struct BatchSwitchResult {
    bool ok = false;
    bool rolledBack = false; // 失败后是否确认已恢复所有已切换的显示器
    // 成功时与请求一一对应；预校验失败时只包含已处理的项，最后一项为失败原因。
    QList<SwitchResult> results;
    QString message;
};

// Qt 界面使用的 Win32 显示核心。
//
// 沿用原版 QRes（qreslib.c）的思路：
//   1. 递增索引调用 EnumDisplaySettingsEx 枚举模式；
//   2. 按“宽、高、刷新率、当前色深”精确匹配（不自动把 59 Hz 改成 60 Hz）；
//   3. 把匹配模式交给 ChangeDisplaySettingsEx。
//
// 为现代 Windows 做的必要调整：
//   - 使用具体显示器的 deviceName，而不是原版只面向主屏的 NULL；
//   - 使用 CDS_FULLSCREEN 做临时切换，不写注册表；不再附带 CDS_SET_PRIMARY，
//     因为对副屏设置该标志会把副屏改成主显示器；
//   - 只提交宽、高、刷新率、色深字段，保留 Windows 管理的显示器相对位置和方向；
//   - 驱动拒绝/不支持/缺屏等情况返回可分类、可显示的错误，而不是简单 BOOL。
class DisplayManager
{
public:
    DisplayManager() = default;

    // 重新调用 EnumDisplayDevicesW / EnumDisplaySettingsExW 取得当前显示器与模式。
    void refresh();
    const QList<DisplayInfo> &displays() const { return m_displays; }

    // 查找目标显示器。preferredDeviceName 非空时只按设备名匹配，
    // 避免预设对应的显示器断开后误切到序号相同的另一台显示器。
    const DisplayInfo *resolveTarget(const QString &preferredDeviceName,
                                     int fallbackDisplayIndex) const;

    // 返回指定显示器在当前色深下枚举到的所有唯一模式，按宽、高、刷新率排序。
    QList<DisplayMode> availableModes(const QString &deviceName) const;

    // 单台显示器切换。函数开头会刷新设备/当前模式缓存。
    SwitchResult applyMode(const ModeRequest &request);

    // 多台显示器一起切换：先校验全部目标，再逐台应用；中途失败则逆序回滚已切换项。
    BatchSwitchResult applyModes(const QList<ModeRequest> &requests);

    // 把当前每个显示器的模式打包成恢复点，用于 PresetStore::ensureRestorePoints()。
    QList<RestorePoint> captureRestorePoints() const;

    // 将 ChangeDisplaySettingsEx 返回码翻译为中文说明。
    static QString describeSwitchCode(qint32 code);

private:
    QList<DisplayInfo> m_displays;
};
