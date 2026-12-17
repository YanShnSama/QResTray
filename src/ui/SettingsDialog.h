#pragma once

#include <QDialog>

class PresetStore;
class ToggleSwitch;

// “设置”模态窗口：控制是否在切换前弹确认框，以及是否发送系统托盘通知。
// 点击“保存设置”时直接写入 PresetStore；写盘失败会弹提示并保持窗口打开。
class SettingsDialog final : public QDialog
{
    Q_OBJECT

public:
    explicit SettingsDialog(PresetStore *store, QWidget *parent = nullptr);

    void accept() override;

private:
    PresetStore *m_store = nullptr;
    ToggleSwitch *m_confirmSwitch = nullptr;
    ToggleSwitch *m_notificationsSwitch = nullptr;
};
