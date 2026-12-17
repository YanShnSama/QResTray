#include "DisplayManager.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <QSet>

#include <algorithm>
#include <utility>

namespace {

QString fromWide(const WCHAR *text)
{
    return text ? QString::fromWCharArray(text) : QString();
}

LPCWSTR widePtr(const QString &text)
{
    return reinterpret_cast<LPCWSTR>(text.utf16());
}

QString win32ErrorText(DWORD error)
{
    if (error == 0)
        return QString();
    LPWSTR buffer = nullptr;
    const DWORD length = FormatMessageW(
        FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
        nullptr, error, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT),
        reinterpret_cast<LPWSTR>(&buffer), 0, nullptr);
    QString text;
    if (length > 0 && buffer != nullptr) {
        text = QString::fromWCharArray(buffer, static_cast<int>(length));
        text.remove(QLatin1Char('\r'));
        text.remove(QLatin1Char('\n'));
        text = text.trimmed();
    }
    if (buffer)
        LocalFree(buffer);
    return text;
}

bool readCurrentMode(const QString &deviceName, DEVMODEW *mode)
{
    DEVMODEW current{};
    current.dmSize = sizeof(current);
    if (!EnumDisplaySettingsExW(widePtr(deviceName), ENUM_CURRENT_SETTINGS, &current, 0))
        return false;
    *mode = current;
    return true;
}

bool modeMatches(const DEVMODEW &mode, int width, int height, int refreshRate)
{
    return static_cast<int>(mode.dmPelsWidth) == width
        && static_cast<int>(mode.dmPelsHeight) == height
        && static_cast<int>(mode.dmDisplayFrequency) == refreshRate;
}

// 与 qreslib.c 的 FindReqQResMode / SwitchQResNT 相同的模式查找方式：
// 从索引 0 开始递增调用枚举 API，返回第一个像素尺寸、刷新率和色深都相等的模式。
// 不同驱动返回的模式顺序可能不同；这里保留“第一个精确匹配”的语义，和 QRes 一致。
bool findSupportedMode(const QString &deviceName, int width, int height, int refreshRate,
                       int bitsPerPixel)
{
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    for (DWORD index = 0;
         EnumDisplaySettingsExW(widePtr(deviceName), index, &mode, 0);
         ++index) {
        if (static_cast<int>(mode.dmBitsPerPel) != bitsPerPixel)
            continue;
        if (modeMatches(mode, width, height, refreshRate))
            return true;
    }
    return false;
}

QList<DisplayMode> enumerateUniqueModes(const QString &deviceName, int bitsPerPixel)
{
    QList<DisplayMode> modes;
    QSet<QString> seen;
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    for (DWORD index = 0;
         EnumDisplaySettingsExW(widePtr(deviceName), index, &mode, 0);
         ++index) {
        // 预设不单独保存色深，界面只列出与当前色深相同的模式。
        if (static_cast<int>(mode.dmBitsPerPel) != bitsPerPixel)
            continue;
        if (mode.dmPelsWidth == 0 || mode.dmPelsHeight == 0 || mode.dmDisplayFrequency == 0)
            continue;

        DisplayMode entry;
        entry.width = static_cast<int>(mode.dmPelsWidth);
        entry.height = static_cast<int>(mode.dmPelsHeight);
        entry.refreshRate = static_cast<int>(mode.dmDisplayFrequency);
        entry.bitsPerPixel = bitsPerPixel;
        const QString key = QStringLiteral("%1x%2@%3").arg(entry.width).arg(entry.height).arg(entry.refreshRate);
        if (seen.contains(key))
            continue;
        seen.insert(key);
        modes.append(entry);
    }
    std::sort(modes.begin(), modes.end(), [](const DisplayMode &left, const DisplayMode &right) {
        if (left.width != right.width)
            return left.width < right.width;
        if (left.height != right.height)
            return left.height < right.height;
        return left.refreshRate < right.refreshRate;
    });
    return modes;
}

// 构造 ChangeDisplaySettingsEx 要提交的 DEVMODE。
// 以当前模式为底稿以保留方向等设置；dmFields 只声明要修改的 4 个字段，
// 不修改显示器位置，因此不会破坏 Windows 为多屏设置的相对排列。
DEVMODEW makeTargetMode(const DEVMODEW &current, int width, int height, int refreshRate)
{
    DEVMODEW target = current;
    target.dmPelsWidth = static_cast<DWORD>(width);
    target.dmPelsHeight = static_cast<DWORD>(height);
    target.dmDisplayFrequency = static_cast<DWORD>(refreshRate);
    target.dmFields = DM_BITSPERPEL | DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFREQUENCY;
    return target;
}

// 对单台显示器提交临时模式。CDS_FULLSCREEN 的行为与原版 QRes 默认不写注册表的
// 临时切换对齐：设置立即生效，但注销/重启后由 Windows 恢复原有保存的模式。
// 不传 CDS_UPDATEREGISTRY（原版只有显式 /S 才写注册表）。
LONG commitTemporaryMode(const QString &deviceName, const DEVMODEW &mode)
{
    return ChangeDisplaySettingsExW(widePtr(deviceName), const_cast<DEVMODEW *>(&mode),
                                    nullptr, CDS_FULLSCREEN, nullptr);
}

QString win32ErrorSuffix(DWORD error)
{
    if (error == 0)
        return QString();
    const QString detail = win32ErrorText(error);
    if (detail.isEmpty())
        return QStringLiteral("；Windows 错误码 %1").arg(error);
    return QStringLiteral("；Windows 错误 %1：%2").arg(error).arg(detail);
}

SwitchResult missingDisplayResult(const ModeRequest &request)
{
    SwitchResult result;
    result.error = SwitchError::DisplayNotFound;
    result.deviceName = request.deviceName;
    result.displayIndex = request.fallbackDisplayIndex;
    result.width = request.width;
    result.height = request.height;
    result.refreshRate = request.refreshRate;
    if (!request.deviceName.isEmpty()) {
        result.message = QStringLiteral("找不到预设对应的显示器 %1。它可能已断开或设备名已变化，请编辑预设重新选择目标显示器。")
                             .arg(request.deviceName);
    } else {
        result.message = QStringLiteral("找不到序号为 %1 的显示器，请检查显示器连接或编辑预设。")
                             .arg(request.fallbackDisplayIndex + 1);
    }
    return result;
}

SwitchResult failedChangeResult(const ModeRequest &request, const DisplayInfo &display,
                                LONG code, DWORD win32Error)
{
    SwitchResult result;
    result.displayIndex = display.index;
    result.deviceName = display.deviceName;
    result.width = request.width;
    result.height = request.height;
    result.refreshRate = request.refreshRate;
    result.systemCode = static_cast<qint32>(code);
    result.win32Error = static_cast<quint32>(win32Error);
    result.error = (code == DISP_CHANGE_BADMODE) ? SwitchError::ModeNotSupported
                                                 : SwitchError::ChangeFailed;
    const QString label = display.label();
    const QString modeText = formatDisplayMode(request.width, request.height, request.refreshRate);
    if (code == DISP_CHANGE_BADMODE) {
        result.message = QStringLiteral("%1 的显卡驱动不接受 %2（DISP_CHANGE_BADMODE，代码 %3）")
                             .arg(label, modeText).arg(static_cast<qint32>(code));
    } else {
        result.message = QStringLiteral("%1 无法切换到 %2：%3（返回码 %4）%5")
                             .arg(label, modeText, DisplayManager::describeSwitchCode(static_cast<qint32>(code)))
                             .arg(static_cast<qint32>(code))
                             .arg(win32ErrorSuffix(win32Error));
    }
    return result;
}

} // namespace

QString DisplayInfo::label() const
{
    QString text = QStringLiteral("显示器 %1").arg(index + 1);
    if (primary)
        text += QStringLiteral("（主显示器）");
    return text;
}

QString DisplayManager::describeSwitchCode(qint32 code)
{
    switch (code) {
    case DISP_CHANGE_SUCCESSFUL:
        return QStringLiteral("切换成功");
    case DISP_CHANGE_RESTART:
        return QStringLiteral("需要重启 Windows 才能应用该模式");
    case DISP_CHANGE_FAILED:
        return QStringLiteral("显示驱动程序拒绝了该模式");
    case DISP_CHANGE_BADMODE:
        return QStringLiteral("不支持该显示模式");
    case DISP_CHANGE_NOTUPDATED:
        return QStringLiteral("无法更新显示设置");
    case DISP_CHANGE_BADFLAGS:
        return QStringLiteral("传入了无效的切换标志");
    case DISP_CHANGE_BADPARAM:
        return QStringLiteral("传入了无效参数");
#ifdef DISP_CHANGE_BADDUALVIEW
    case DISP_CHANGE_BADDUALVIEW:
        return QStringLiteral("该模式不支持 DualView 多显示器配置");
#endif
    default:
        return QStringLiteral("未知的显示切换错误");
    }
}

void DisplayManager::refresh()
{
    QList<DisplayInfo> active;
    int ordinal = 0;

    // 枚举适配器级别的显示设备（不是显卡列表）。只保留连接到桌面且不是镜像驱动的项。
    for (DWORD deviceNumber = 0;; ++deviceNumber) {
        DISPLAY_DEVICEW device{};
        device.cb = sizeof(device);
        if (!EnumDisplayDevicesW(nullptr, deviceNumber, &device, 0))
            break;
        if ((device.StateFlags & DISPLAY_DEVICE_ATTACHED_TO_DESKTOP) == 0)
            continue;
        if (device.StateFlags & DISPLAY_DEVICE_MIRRORING_DRIVER)
            continue;

        const QString deviceName = fromWide(device.DeviceName);
        if (deviceName.isEmpty())
            continue;
        DEVMODEW current{};
        if (!readCurrentMode(deviceName, &current))
            continue;

        DisplayInfo info;
        info.index = ordinal++;
        info.deviceName = deviceName;
        info.adapterName = fromWide(device.DeviceString);
        info.monitorName = info.adapterName;
        info.primary = (device.StateFlags & DISPLAY_DEVICE_PRIMARY_DEVICE) != 0;
        info.position = QPoint(static_cast<int>(current.dmPosition.x),
                               static_cast<int>(current.dmPosition.y));
        info.width = static_cast<int>(current.dmPelsWidth);
        info.height = static_cast<int>(current.dmPelsHeight);
        info.refreshRate = static_cast<int>(current.dmDisplayFrequency);
        info.bitsPerPixel = static_cast<int>(current.dmBitsPerPel);

        // 再枚举该输出所连接的显示器，取得更友好的名称（取不到就沿用适配器名称）。
        DISPLAY_DEVICEW monitor{};
        monitor.cb = sizeof(monitor);
        if (EnumDisplayDevicesW(device.DeviceName, 0, &monitor, 0)) {
            const QString monitorName = fromWide(monitor.DeviceString);
            if (!monitorName.isEmpty())
                info.monitorName = monitorName;
        }
        active.append(info);
    }

    m_displays = active;
}

const DisplayInfo *DisplayManager::resolveTarget(const QString &preferredDeviceName,
                                                 int fallbackDisplayIndex) const
{
    if (!preferredDeviceName.isEmpty()) {
        // 设备名在 Windows 中不区分大小写。指定了设备名后不再回退到序号，
        // 否则断开的 DISPLAY2 可能误切到重新编号后占用序号 1 的另一台显示器。
        for (const DisplayInfo &display : m_displays) {
            if (display.deviceName.compare(preferredDeviceName, Qt::CaseInsensitive) == 0)
                return &display;
        }
        return nullptr;
    }
    if (fallbackDisplayIndex >= 0 && fallbackDisplayIndex < m_displays.size())
        return &m_displays.at(fallbackDisplayIndex);
    return nullptr;
}

QList<DisplayMode> DisplayManager::availableModes(const QString &deviceName) const
{
    const DisplayInfo *display = resolveTarget(deviceName, -1);
    if (!display)
        return {};
    return enumerateUniqueModes(display->deviceName, display->bitsPerPixel);
}

QList<RestorePoint> DisplayManager::captureRestorePoints() const
{
    QList<RestorePoint> points;
    for (const DisplayInfo &display : m_displays) {
        RestorePoint point;
        point.deviceName = display.deviceName;
        point.displayIndex = display.index;
        point.width = display.width;
        point.height = display.height;
        point.refreshRate = display.refreshRate;
        points.append(point);
    }
    return points;
}

SwitchResult DisplayManager::applyMode(const ModeRequest &request)
{
    refresh();
    const DisplayInfo *display = resolveTarget(request.deviceName, request.fallbackDisplayIndex);
    if (!display)
        return missingDisplayResult(request);

    SwitchResult result;
    result.deviceName = display->deviceName;
    result.displayIndex = display->index;
    result.width = request.width;
    result.height = request.height;
    result.refreshRate = request.refreshRate;

    // 先读取驱动此刻的真实当前模式，而不是只相信可能已过期的菜单标签。
    DEVMODEW current{};
    if (!readCurrentMode(display->deviceName, &current)) {
        result.error = SwitchError::ChangeFailed;
        result.win32Error = static_cast<quint32>(GetLastError());
        result.message = QStringLiteral("无法读取%1的当前显示模式%2")
                             .arg(display->label(), win32ErrorSuffix(result.win32Error));
        return result;
    }

    // 与原版 CompleteQResPars 的 QF_NOSWITCH 对应：已经是目标模式就不打扰驱动。
    if (modeMatches(current, request.width, request.height, request.refreshRate)) {
        result.ok = true;
        result.alreadyCurrent = true;
        result.message = QStringLiteral("%1 已处于 %2，无需切换。")
                             .arg(display->label(), formatDisplayMode(request.width, request.height, request.refreshRate));
        return result;
    }

    if (request.width < PresetLimits::MinWidth || request.width > PresetLimits::MaxWidth
        || request.height < PresetLimits::MinHeight || request.height > PresetLimits::MaxHeight
        || request.refreshRate < PresetLimits::MinRefreshRate
        || request.refreshRate > PresetLimits::MaxRefreshRate) {
        result.error = SwitchError::ModeNotSupported;
        result.message = QStringLiteral("%1 不支持 %2：参数超出允许范围")
                             .arg(display->label(), formatDisplayMode(request.width, request.height, request.refreshRate));
        return result;
    }

    const int bitsPerPixel = static_cast<int>(current.dmBitsPerPel);
    if (!findSupportedMode(display->deviceName, request.width, request.height,
                           request.refreshRate, bitsPerPixel)) {
        // 这一步对应 QRes 的“模式不存在”：EnumDisplaySettings 遍历后没有精确匹配项。
        // 此时不调用 ChangeDisplaySettingsEx，确保错误分类明确且不改动桌面。
        result.error = SwitchError::ModeNotSupported;
        result.message = QStringLiteral("%1 不支持 %2（当前色深 %3 位），未枚举到完全匹配的模式")
                             .arg(display->label(), formatDisplayMode(request.width, request.height, request.refreshRate))
                             .arg(bitsPerPixel);
        return result;
    }

    const DEVMODEW target = makeTargetMode(current, request.width, request.height, request.refreshRate);
    SetLastError(0);
    const LONG code = commitTemporaryMode(display->deviceName, target);
    const DWORD win32Error = GetLastError();
    result.systemCode = static_cast<qint32>(code);
    result.win32Error = static_cast<quint32>(win32Error);
    if (code != DISP_CHANGE_SUCCESSFUL)
        return failedChangeResult(request, *display, code, win32Error);

    result.ok = true;
    result.message = QStringLiteral("%1 已切换为 %2。")
                         .arg(display->label(), formatDisplayMode(request.width, request.height, request.refreshRate));
    refresh(); // 让随后的菜单重建看到新的当前模式
    return result;
}

BatchSwitchResult DisplayManager::applyModes(const QList<ModeRequest> &requests)
{
    BatchSwitchResult batch;
    if (requests.isEmpty()) {
        batch.message = QStringLiteral("没有可以恢复的显示器。");
        return batch;
    }

    refresh();

    struct PlannedChange {
        ModeRequest request;
        DisplayInfo display;
        DEVMODEW previous{};
        DEVMODEW target{};
        SwitchResult result;
        bool needsChange = false;
    };

    QList<PlannedChange> plans;
    plans.reserve(requests.size());
    QSet<QString> targetedDevices;

    // 第一遍只校验和准备，不调用 ChangeDisplaySettingsEx。只要有任何一台不支持，
    // 整个批次在开始之前就失败，因此不会出现半切换状态。
    for (const ModeRequest &request : requests) {
        const DisplayInfo *display = resolveTarget(request.deviceName, request.fallbackDisplayIndex);
        if (!display) {
            batch.results.append(missingDisplayResult(request));
            batch.message = batch.results.constLast().message;
            batch.rolledBack = true; // 还没有做任何更改
            return batch;
        }

        PlannedChange plan;
        plan.request = request;
        plan.display = *display;
        plan.result.deviceName = display->deviceName;
        plan.result.displayIndex = display->index;
        plan.result.width = request.width;
        plan.result.height = request.height;
        plan.result.refreshRate = request.refreshRate;
        batch.results.append(plan.result);

        const QString deviceKey = display->deviceName.toLower();
        if (targetedDevices.contains(deviceKey)) {
            batch.results.last().error = SwitchError::ChangeFailed;
            batch.results.last().message = QStringLiteral("同一个批次里有多项请求指向%1，已取消。")
                                                .arg(display->label());
            batch.message = batch.results.constLast().message;
            batch.rolledBack = true;
            return batch;
        }
        targetedDevices.insert(deviceKey);

        if (!readCurrentMode(display->deviceName, &plan.previous)) {
            const DWORD error = GetLastError();
            batch.results.last().error = SwitchError::ChangeFailed;
            batch.results.last().win32Error = static_cast<quint32>(error);
            batch.results.last().message = QStringLiteral("无法读取%1的当前显示模式%2")
                                                .arg(display->label(), win32ErrorSuffix(error));
            batch.message = batch.results.constLast().message;
            batch.rolledBack = true;
            return batch;
        }

        if (modeMatches(plan.previous, request.width, request.height, request.refreshRate)) {
            plan.result.ok = true;
            plan.result.alreadyCurrent = true;
            plan.result.message = QStringLiteral("%1 已处于 %2。")
                                      .arg(display->label(), formatDisplayMode(request.width, request.height, request.refreshRate));
            plans.append(plan);
            batch.results.last() = plan.result;
            continue;
        }

        const int bitsPerPixel = static_cast<int>(plan.previous.dmBitsPerPel);
        if (!findSupportedMode(display->deviceName, request.width, request.height,
                               request.refreshRate, bitsPerPixel)) {
            batch.results.last().error = SwitchError::ModeNotSupported;
            batch.results.last().message = QStringLiteral("%1 不支持 %2（当前色深 %3 位），未枚举到完全匹配的模式")
                                                .arg(display->label(), formatDisplayMode(request.width, request.height, request.refreshRate))
                                                .arg(bitsPerPixel);
            batch.message = batch.results.constLast().message;
            batch.rolledBack = true;
            return batch;
        }

        plan.needsChange = true;
        plan.target = makeTargetMode(plan.previous, request.width, request.height, request.refreshRate);
        plans.append(plan);
    }

    // 第二遍开始真正切换。任意一台失败时，把此前已经成功的显示器逆序切回原模式。
    QList<int> applied;
    for (int i = 0; i < plans.size(); ++i) {
        PlannedChange &plan = plans[i];
        if (!plan.needsChange)
            continue;

        SetLastError(0);
        const LONG code = commitTemporaryMode(plan.display.deviceName, plan.target);
        const DWORD win32Error = GetLastError();
        if (code == DISP_CHANGE_SUCCESSFUL) {
            plan.result.ok = true;
            plan.result.alreadyCurrent = false;
            plan.result.systemCode = static_cast<qint32>(code);
            plan.result.win32Error = 0;
            plan.result.message = QStringLiteral("%1 已切换为 %2。")
                                      .arg(plan.display.label(), formatDisplayMode(plan.request.width, plan.request.height, plan.request.refreshRate));
            batch.results[i] = plan.result;
            applied.append(i);
            continue;
        }

        batch.results[i] = failedChangeResult(plan.request, plan.display, code, win32Error);
        QString message = batch.results.at(i).message;
        if (applied.isEmpty()) {
            batch.rolledBack = true;
            message += QStringLiteral("。没有对任何显示器进行更改");
        } else {
            QStringList rollbackFailures;
            for (int j = applied.size() - 1; j >= 0; --j) {
                PlannedChange &changed = plans[applied.at(j)];
                DEVMODEW rollback = changed.previous;
                rollback.dmFields = DM_BITSPERPEL | DM_PELSWIDTH | DM_PELSHEIGHT | DM_DISPLAYFREQUENCY;
                SetLastError(0);
                const LONG rollbackCode = commitTemporaryMode(changed.display.deviceName, rollback);
                if (rollbackCode != DISP_CHANGE_SUCCESSFUL) {
                    const DWORD rollbackError = GetLastError();
                    rollbackFailures.append(QStringLiteral("%1（返回码 %2%3）")
                                                .arg(changed.display.label())
                                                .arg(static_cast<qint32>(rollbackCode))
                                                .arg(win32ErrorSuffix(rollbackError)));
                }
            }
            if (rollbackFailures.isEmpty()) {
                batch.rolledBack = true;
                message += QStringLiteral("。已将本次已切换的显示器恢复到切换前模式");
            } else {
                batch.rolledBack = false;
                message += QStringLiteral("。自动回滚未完全成功：%1。请使用“恢复默认分辨率”或 Windows 显示设置检查各显示器")
                               .arg(rollbackFailures.join(QStringLiteral("；")));
            }
        }
        refresh();
        batch.message = message;
        return batch;
    }

    refresh();
    batch.ok = true;
    batch.rolledBack = false;
    for (int i = 0; i < plans.size(); ++i)
        batch.results[i] = plans.at(i).result;

    const int changedCount = applied.size();
    if (changedCount == 0) {
        batch.message = QStringLiteral("所有显示器都已处于目标模式，无需切换。");
    } else if (changedCount < plans.size()) {
        batch.message = QStringLiteral("已切换 %1 台显示器，其余 %2 台原本就处于目标模式。")
                            .arg(changedCount)
                            .arg(plans.size() - changedCount);
    } else {
        batch.message = QStringLiteral("已切换 %1 台显示器。").arg(changedCount);
    }
    return batch;
}
