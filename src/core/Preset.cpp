#include "Preset.h"

QString formatDisplayMode(int width, int height, int refreshRate)
{
    return QStringLiteral("%1 × %2 @ %3 Hz").arg(width).arg(height).arg(refreshRate);
}

bool Preset::isValid() const
{
    if (id.trimmed().isEmpty() || id.size() > 64)
        return false;
    if (name.trimmed().isEmpty() || name.size() > PresetLimits::MaxNameLength)
        return false;
    if (displayIndex < 0 || displayIndex > PresetLimits::MaxDisplayIndex)
        return false;
    if (deviceName.size() > PresetLimits::MaxDeviceNameLength)
        return false;
    if (width < PresetLimits::MinWidth || width > PresetLimits::MaxWidth)
        return false;
    if (height < PresetLimits::MinHeight || height > PresetLimits::MaxHeight)
        return false;
    if (refreshRate < PresetLimits::MinRefreshRate
        || refreshRate > PresetLimits::MaxRefreshRate) {
        return false;
    }
    return true;
}

bool RestorePoint::isValid() const
{
    if (deviceName.trimmed().isEmpty()
        || deviceName.size() > PresetLimits::MaxDeviceNameLength) {
        return false;
    }
    if (displayIndex < 0 || displayIndex > PresetLimits::MaxDisplayIndex)
        return false;
    if (width < PresetLimits::MinWidth || width > PresetLimits::MaxWidth)
        return false;
    if (height < PresetLimits::MinHeight || height > PresetLimits::MaxHeight)
        return false;
    if (refreshRate < PresetLimits::MinRefreshRate
        || refreshRate > PresetLimits::MaxRefreshRate) {
        return false;
    }
    return true;
}
