#pragma once

#include "Preset.h"

#include <QList>
#include <QObject>
#include <QString>

#include <optional>

// JSON 预设仓库。
//
// 文件固定由调用方传入（程序里就是 exe 同目录的 qres-presets.json）。
// 所有写操作都通过 QSaveFile 原子提交，并且只在磁盘写入成功后才更新内存、
// 发出 changed()；失败时内存保持原样，界面不会出现“看起来保存成功”的状态。
class PresetStore : public QObject
{
    Q_OBJECT

public:
    static constexpr int CurrentSchemaVersion = 1;

    explicit PresetStore(QString filePath, QObject *parent = nullptr);

    // 读取配置。文件不存在视为空配置并返回 true。
    // 文件内容损坏或结构不受支持时，会先把原文件改名备份，再以空配置启动，
    // 备份说明放在 loadNotice()；无法读取或版本高于本程序时返回 false。
    bool load(QString *error = nullptr);

    QString filePath() const { return m_filePath; }
    QString loadNotice() const { return m_loadNotice; }

    const QList<Preset> &presets() const { return m_presets; }
    const QList<RestorePoint> &restorePoints() const { return m_restorePoints; }
    const AppSettings &settings() const { return m_settings; }

    std::optional<Preset> presetById(const QString &id) const;
    const RestorePoint *restorePointForDevice(const QString &deviceName) const;

    // 生成一个当前不存在的“新预设 / 新预设 2 …”名称，供新增对话框预填。
    QString suggestPresetName() const;

    bool addPreset(const Preset &preset, QString *error = nullptr);
    bool updatePreset(const Preset &preset, QString *error = nullptr);
    bool removePreset(const QString &id, QString *error = nullptr);
    // 保存“切换前确认 / 显示系统通知”两个开关；写盘失败时恢复旧设置。
    bool updateSettings(const AppSettings &settings, QString *error = nullptr);

    // 将本次启动枚举到的显示器模式登记为恢复点。
    // - 首次出现的 deviceName：记录当前模式作为恢复点；
    // - 已存在的 deviceName：只更新 displayIndex，绝不覆盖首次记录的分辨率；
    // - 本次未连接的旧恢复点：原样保留，方便显示器重新接入后继续使用。
    bool ensureRestorePoints(const QList<RestorePoint> &currentModes, QString *error = nullptr);

signals:
    // 预设/恢复点已成功写入磁盘并更新内存。
    void changed();

private:
    bool writeFile(QString *error);
    bool recoverInvalidFile(const QString &reason, QString *error);
    static bool sameDeviceName(const QString &left, const QString &right);

    QString m_filePath;
    QList<Preset> m_presets;
    QList<RestorePoint> m_restorePoints;
    AppSettings m_settings;
    QString m_loadNotice;
    // load() 失败（尤其是遇到更高版本配置）后禁止写入，避免覆盖未能读取的文件。
    bool m_loadFailed = false;
};
