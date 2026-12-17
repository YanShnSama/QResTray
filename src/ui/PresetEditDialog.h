#pragma once

#include "../core/DisplayManager.h"
#include "../core/Preset.h"

#include <QDialog>
#include <QList>

#include <optional>

class QComboBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class PresetStore;

// 添加/编辑单条预设的模态对话框。
//
// 宽、高、刷新率既可以直接输入，也可以从该显示器实际枚举出的模式中选择。
// 当前显示器不支持某个手输模式时只给出橙色提示、仍允许保存，这样驱动/显示器
// 变化后由切换逻辑给出明确的“不受支持”气泡，而不是把用户锁在编辑框里。
class PresetEditDialog : public QDialog
{
    Q_OBJECT

public:
    PresetEditDialog(PresetStore *store, DisplayManager *displayManager,
                     const Preset *existing = nullptr, QWidget *parent = nullptr);

    // accept() 成功后才有效。
    Preset preset() const { return m_result; }
    void accept() override;

private slots:
    void onDisplayChanged(int comboIndex);
    void onModeActivated(int comboIndex);
    void onModeFieldChanged();

private:
    const DisplayInfo *selectedDisplay() const;
    void populateDisplays();
    void populateModes(int width, int height, int refreshRate);
    void setModeFields(int width, int height, int refreshRate);
    void syncModeComboToFields();
    void updateSupportStatus();
    void showInputWarning(const QString &text);

    PresetStore *m_store = nullptr;
    DisplayManager *m_displayManager = nullptr;
    std::optional<Preset> m_editing;
    Preset m_result;
    QList<DisplayMode> m_availableModes;
    bool m_originalTargetMissing = false;

    QLineEdit *m_nameEdit = nullptr;
    QComboBox *m_displayCombo = nullptr;
    QComboBox *m_modeCombo = nullptr;
    QLabel *m_noticeLabel = nullptr;
    QLabel *m_supportLabel = nullptr;
    QSpinBox *m_widthSpin = nullptr;
    QSpinBox *m_heightSpin = nullptr;
    QSpinBox *m_refreshSpin = nullptr;
};
