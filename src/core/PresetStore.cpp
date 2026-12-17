#include "PresetStore.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSaveFile>
#include <QSet>
#include <QStringList>

#include <cmath>
#include <limits>
#include <utility>

namespace {

// QJsonValue::toInt() 会把 1920.5 之类的值截断，因此这里只接受真正的整数。
bool readInteger(const QJsonValue &value, int *result)
{
    if (!value.isDouble())
        return false;
    const double number = value.toDouble();
    if (!std::isfinite(number) || std::floor(number) != number)
        return false;
    if (number < static_cast<double>(std::numeric_limits<int>::min())
        || number > static_cast<double>(std::numeric_limits<int>::max())) {
        return false;
    }
    *result = static_cast<int>(number);
    return true;
}

bool readModeFields(const QJsonObject &object, int *width, int *height, int *refreshRate)
{
    return readInteger(object.value(QStringLiteral("width")), width)
        && readInteger(object.value(QStringLiteral("height")), height)
        && readInteger(object.value(QStringLiteral("refreshRate")), refreshRate);
}

QJsonObject presetToJson(const Preset &preset)
{
    QJsonObject object;
    object.insert(QStringLiteral("id"), preset.id);
    object.insert(QStringLiteral("name"), preset.name);
    object.insert(QStringLiteral("displayIndex"), preset.displayIndex);
    if (!preset.deviceName.isEmpty())
        object.insert(QStringLiteral("deviceName"), preset.deviceName);
    object.insert(QStringLiteral("width"), preset.width);
    object.insert(QStringLiteral("height"), preset.height);
    object.insert(QStringLiteral("refreshRate"), preset.refreshRate);
    return object;
}

QJsonObject restorePointToJson(const RestorePoint &point)
{
    QJsonObject object;
    object.insert(QStringLiteral("deviceName"), point.deviceName);
    object.insert(QStringLiteral("displayIndex"), point.displayIndex);
    object.insert(QStringLiteral("width"), point.width);
    object.insert(QStringLiteral("height"), point.height);
    object.insert(QStringLiteral("refreshRate"), point.refreshRate);
    return object;
}

// 解析一条预设。任何字段类型错误或数值越界都返回 false，由 load() 跳过并提示。
bool presetFromJson(const QJsonObject &object, Preset *preset)
{
    Preset parsed;
    const QJsonValue idValue = object.value(QStringLiteral("id"));
    const QJsonValue nameValue = object.value(QStringLiteral("name"));
    if (!idValue.isString() || !nameValue.isString())
        return false;

    parsed.id = idValue.toString();
    parsed.name = nameValue.toString();
    if (!readInteger(object.value(QStringLiteral("displayIndex")), &parsed.displayIndex))
        return false;
    if (!readModeFields(object, &parsed.width, &parsed.height, &parsed.refreshRate))
        return false;

    const QJsonValue deviceValue = object.value(QStringLiteral("deviceName"));
    if (!deviceValue.isUndefined() && !deviceValue.isNull()) {
        // deviceName 可省略，但写了就必须是字符串，避免把数字静默当成空设备名。
        if (!deviceValue.isString())
            return false;
        parsed.deviceName = deviceValue.toString();
    }

    if (!parsed.isValid())
        return false;
    *preset = parsed;
    return true;
}

bool restorePointFromJson(const QJsonObject &object, RestorePoint *point)
{
    RestorePoint parsed;
    const QJsonValue deviceValue = object.value(QStringLiteral("deviceName"));
    if (!deviceValue.isString())
        return false;
    parsed.deviceName = deviceValue.toString();
    if (!readInteger(object.value(QStringLiteral("displayIndex")), &parsed.displayIndex))
        return false;
    if (!readModeFields(object, &parsed.width, &parsed.height, &parsed.refreshRate))
        return false;
    if (!parsed.isValid())
        return false;
    *point = parsed;
    return true;
}

} // namespace

PresetStore::PresetStore(QString filePath, QObject *parent)
    : QObject(parent)
    , m_filePath(std::move(filePath))
{
}

bool PresetStore::sameDeviceName(const QString &left, const QString &right)
{
    return !left.isEmpty() && left.compare(right, Qt::CaseInsensitive) == 0;
}

bool PresetStore::load(QString *error)
{
    m_presets.clear();
    m_restorePoints.clear();
    m_settings = AppSettings{};
    m_loadNotice.clear();
    m_loadFailed = false;

    QFile file(m_filePath);
    if (!file.exists())
        return true;
    if (!file.open(QIODevice::ReadOnly)) {
        m_loadFailed = true;
        if (error) {
            *error = tr("无法读取配置文件“%1”：%2")
                         .arg(QDir::toNativeSeparators(m_filePath), file.errorString());
        }
        return false;
    }

    const QByteArray bytes = file.readAll();
    const QString readError = file.errorString();
    const bool readFailed = file.error() != QFileDevice::NoError;
    file.close();
    if (readFailed) {
        m_loadFailed = true;
        if (error) {
            *error = tr("读取配置文件“%1”失败：%2")
                         .arg(QDir::toNativeSeparators(m_filePath), readError);
        }
        return false;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(bytes, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        return recoverInvalidFile(
            tr("JSON 格式错误：%1").arg(parseError.errorString()), error);
    }
    if (!document.isObject())
        return recoverInvalidFile(tr("JSON 根节点不是对象"), error);

    const QJsonObject root = document.object();
    int version = -1;
    if (!readInteger(root.value(QStringLiteral("version")), &version)) {
        return recoverInvalidFile(tr("缺少整数类型的 version 字段"), error);
    }
    if (version > CurrentSchemaVersion) {
        // 不能备份后覆盖：高版本配置可能包含本程序不认识的数据和语义。
        m_loadFailed = true;
        if (error) {
            *error = tr("配置文件版本为 %1，高于本程序支持的版本 %2。请使用更新版本的 QRes Tray。")
                         .arg(version)
                         .arg(CurrentSchemaVersion);
        }
        return false;
    }
    if (version != CurrentSchemaVersion)
        return recoverInvalidFile(tr("不支持的配置版本 %1").arg(version), error);

    const QJsonValue presetsValue = root.value(QStringLiteral("presets"));
    const QJsonValue restoreValue = root.value(QStringLiteral("restorePoints"));
    if (!presetsValue.isArray())
        return recoverInvalidFile(tr("presets 字段不是数组"), error);
    if (!restoreValue.isUndefined() && !restoreValue.isNull() && !restoreValue.isArray())
        return recoverInvalidFile(tr("restorePoints 字段不是数组"), error);

    QSet<QString> seenPresetIds;
    int skippedPresets = 0;
    const QJsonArray presetArray = presetsValue.toArray();
    for (const QJsonValue &value : presetArray) {
        Preset preset;
        if (!value.isObject() || !presetFromJson(value.toObject(), &preset)
            || seenPresetIds.contains(preset.id)) {
            ++skippedPresets;
            continue;
        }
        seenPresetIds.insert(preset.id);
        m_presets.append(preset);
    }

    int skippedRestorePoints = 0;
    if (restoreValue.isArray()) {
        const QJsonArray restoreArray = restoreValue.toArray();
        for (const QJsonValue &value : restoreArray) {
            RestorePoint point;
            if (!value.isObject() || !restorePointFromJson(value.toObject(), &point))
                ++skippedRestorePoints;
            else if (restorePointForDevice(point.deviceName) != nullptr)
                ++skippedRestorePoints; // 同一显示器的重复恢复点只保留第一条
            else
                m_restorePoints.append(point);
        }
    }

    // settings 是后加的向后兼容字段：旧文件没有它时两个开关都默认为 true。
    // 某个开关类型写错时只忽略该字段，不影响预设和恢复点加载。
    int ignoredSettings = 0;
    const QJsonValue settingsValue = root.value(QStringLiteral("settings"));
    if (!settingsValue.isUndefined() && !settingsValue.isNull()) {
        if (!settingsValue.isObject()) {
            ++ignoredSettings;
        } else {
            const QJsonObject settingsObject = settingsValue.toObject();
            const QJsonValue confirmValue = settingsObject.value(QStringLiteral("confirmBeforeSwitch"));
            if (confirmValue.isBool())
                m_settings.confirmBeforeSwitch = confirmValue.toBool();
            else if (!confirmValue.isUndefined() && !confirmValue.isNull())
                ++ignoredSettings;

            const QJsonValue notifyValue = settingsObject.value(QStringLiteral("showNotifications"));
            if (notifyValue.isBool())
                m_settings.showNotifications = notifyValue.toBool();
            else if (!notifyValue.isUndefined() && !notifyValue.isNull())
                ++ignoredSettings;
        }
    }

    QStringList notices;
    if (skippedPresets > 0 || skippedRestorePoints > 0) {
        notices.append(tr("配置中有 %1 条无效或重复的预设、%2 条无效或重复的恢复点，已忽略；其余内容正常加载。")
                           .arg(skippedPresets)
                           .arg(skippedRestorePoints));
    }
    if (ignoredSettings > 0) {
        notices.append(tr("设置中有 %1 个字段无效，已使用默认值。").arg(ignoredSettings));
    }
    m_loadNotice = notices.join(QLatin1Char(' '));
    return true;
}

bool PresetStore::recoverInvalidFile(const QString &reason, QString *error)
{
    m_presets.clear();
    m_restorePoints.clear();
    m_settings = AppSettings{};
    m_loadNotice.clear();

    // 先在原目录生成不覆盖任何现有文件的备份名，再改名保存损坏的原文件。
    const QString timestamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss"));
    QString backupPath = QStringLiteral("%1.invalid-%2.bak").arg(m_filePath, timestamp);
    int suffix = 2;
    while (QFileInfo::exists(backupPath))
        backupPath = QStringLiteral("%1.invalid-%2-%3.bak").arg(m_filePath, timestamp).arg(suffix++);

    if (QFileInfo::exists(m_filePath) && !QFile::rename(m_filePath, backupPath)) {
        m_loadFailed = true;
        if (error) {
            *error = tr("配置文件“%1”无法加载（%2），且无法创建备份“%3”。请检查文件权限后重试。")
                         .arg(QDir::toNativeSeparators(m_filePath), reason,
                              QDir::toNativeSeparators(backupPath));
        }
        return false;
    }

    m_loadNotice = tr("配置文件无法加载（%1）。原文件已备份为“%2”，程序已使用空配置启动。")
                       .arg(reason, QFileInfo(backupPath).fileName());
    return true;
}

bool PresetStore::writeFile(QString *error)
{
    if (m_loadFailed) {
        if (error) {
            *error = tr("配置文件未能成功加载。为避免覆盖原文件，本次不会写入“%1”。")
                         .arg(QDir::toNativeSeparators(m_filePath));
        }
        return false;
    }

    QJsonArray presetArray;
    for (const Preset &preset : std::as_const(m_presets))
        presetArray.append(presetToJson(preset));
    QJsonArray restoreArray;
    for (const RestorePoint &point : std::as_const(m_restorePoints))
        restoreArray.append(restorePointToJson(point));

    QJsonObject settingsObject;
    settingsObject.insert(QStringLiteral("confirmBeforeSwitch"), m_settings.confirmBeforeSwitch);
    settingsObject.insert(QStringLiteral("showNotifications"), m_settings.showNotifications);

    QJsonObject root;
    root.insert(QStringLiteral("version"), CurrentSchemaVersion);
    root.insert(QStringLiteral("presets"), presetArray);
    root.insert(QStringLiteral("restorePoints"), restoreArray);
    root.insert(QStringLiteral("settings"), settingsObject);
    const QByteArray bytes = QJsonDocument(root).toJson(QJsonDocument::Indented);

    // QSaveFile 先写同目录临时文件，commit() 时再替换目标文件。
    // 进程崩溃、磁盘写满或权限错误时不会留下半截 JSON。
    QSaveFile file(m_filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error) {
            *error = tr("无法写入配置文件“%1”：%2")
                         .arg(QDir::toNativeSeparators(m_filePath), file.errorString());
        }
        return false;
    }
    if (file.write(bytes) != bytes.size()) {
        const QString detail = file.errorString();
        file.cancelWriting();
        if (error) {
            *error = tr("写入配置文件“%1”失败：%2")
                         .arg(QDir::toNativeSeparators(m_filePath), detail);
        }
        return false;
    }
    if (!file.commit()) {
        if (error) {
            *error = tr("保存配置文件“%1”失败：%2")
                         .arg(QDir::toNativeSeparators(m_filePath), file.errorString());
        }
        return false;
    }
    return true;
}

std::optional<Preset> PresetStore::presetById(const QString &id) const
{
    for (const Preset &preset : m_presets) {
        if (preset.id == id)
            return preset;
    }
    return std::nullopt;
}

const RestorePoint *PresetStore::restorePointForDevice(const QString &deviceName) const
{
    for (const RestorePoint &point : m_restorePoints) {
        if (sameDeviceName(point.deviceName, deviceName))
            return &point;
    }
    return nullptr;
}

QString PresetStore::suggestPresetName() const
{
    const QString base = tr("新预设");
    auto nameExists = [this](const QString &candidate) {
        for (const Preset &preset : m_presets) {
            if (preset.name.compare(candidate, Qt::CaseInsensitive) == 0)
                return true;
        }
        return false;
    };
    if (!nameExists(base))
        return base;
    for (int number = 2; number < 10000; ++number) {
        const QString candidate = QStringLiteral("%1 %2").arg(base).arg(number);
        if (!nameExists(candidate))
            return candidate;
    }
    return base;
}

bool PresetStore::addPreset(const Preset &preset, QString *error)
{
    if (!preset.isValid()) {
        if (error)
            *error = tr("预设内容无效，未保存。");
        return false;
    }
    if (presetById(preset.id).has_value()) {
        if (error)
            *error = tr("预设标识已存在，未保存。");
        return false;
    }

    const QList<Preset> before = m_presets;
    m_presets.append(preset);
    if (!writeFile(error)) {
        m_presets = before;
        return false;
    }
    emit changed();
    return true;
}

bool PresetStore::updatePreset(const Preset &preset, QString *error)
{
    if (!preset.isValid()) {
        if (error)
            *error = tr("预设内容无效，未保存。");
        return false;
    }

    int index = -1;
    for (int i = 0; i < m_presets.size(); ++i) {
        if (m_presets.at(i).id == preset.id) {
            index = i;
            break;
        }
    }
    if (index < 0) {
        if (error)
            *error = tr("要编辑的预设已不存在。");
        return false;
    }

    const QList<Preset> before = m_presets;
    m_presets[index] = preset;
    if (!writeFile(error)) {
        m_presets = before;
        return false;
    }
    emit changed();
    return true;
}

bool PresetStore::removePreset(const QString &id, QString *error)
{
    int index = -1;
    for (int i = 0; i < m_presets.size(); ++i) {
        if (m_presets.at(i).id == id) {
            index = i;
            break;
        }
    }
    if (index < 0) {
        if (error)
            *error = tr("要删除的预设已不存在。");
        return false;
    }

    const QList<Preset> before = m_presets;
    m_presets.removeAt(index);
    if (!writeFile(error)) {
        m_presets = before;
        return false;
    }
    emit changed();
    return true;
}

bool PresetStore::updateSettings(const AppSettings &settings, QString *error)
{
    if (m_settings == settings)
        return true; // 没有变化就不必重写文件

    const AppSettings before = m_settings;
    m_settings = settings;
    if (!writeFile(error)) {
        m_settings = before;
        return false;
    }
    emit changed();
    return true;
}

bool PresetStore::ensureRestorePoints(const QList<RestorePoint> &currentModes, QString *error)
{
    const QList<RestorePoint> before = m_restorePoints;
    bool modified = false;

    for (const RestorePoint &current : currentModes) {
        if (!current.isValid()) {
            if (error)
                *error = tr("无法记录恢复点：显示器返回了无效的当前模式。");
            m_restorePoints = before;
            return false;
        }

        RestorePoint *existing = nullptr;
        for (RestorePoint &point : m_restorePoints) {
            if (sameDeviceName(point.deviceName, current.deviceName)) {
                existing = &point;
                break;
            }
        }
        if (existing == nullptr) {
            // 首次见到此显示器：此刻的当前模式就是“默认分辨率”基准。
            m_restorePoints.append(current);
            modified = true;
        } else if (existing->displayIndex != current.displayIndex) {
            // 枚举顺序变化时只更新序号，恢复目标保持不变。
            existing->displayIndex = current.displayIndex;
            modified = true;
        }
    }

    if (!modified)
        return true;
    if (!writeFile(error)) {
        m_restorePoints = before;
        return false;
    }
    emit changed();
    return true;
}
