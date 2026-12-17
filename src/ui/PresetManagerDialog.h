#pragma once

#include <QDialog>
#include <QString>

class QPushButton;
class QLabel;
class QTableWidget;
class DisplayManager;
class PresetStore;
struct Preset;
struct DisplayInfo;

// “管理预设”模态窗口：表格列出用户预设和内置恢复点，支持新增、编辑、删除。
// 恢复点是首次识别显示器时记录的模式，只能在表格中查看，不能编辑或删除。
class PresetManagerDialog : public QDialog
{
    Q_OBJECT

public:
    PresetManagerDialog(PresetStore *store, DisplayManager *displayManager,
                        QWidget *parent = nullptr);

private slots:
    void reloadTable();
    void updateButtons();
    void addPreset();
    void editSelected();
    void deleteSelected();

private:
    struct RowSelection {
        QString kind; // "preset" 或 "restore"
        QString key;  // 预设 id 或恢复点 deviceName
        bool isValid() const { return !kind.isEmpty() && !key.isEmpty(); }
        bool isUserPreset() const { return kind == QStringLiteral("preset"); }
    };

    RowSelection selectedRow() const;
    void selectUserPreset(const QString &id);
    void showStorageError(const QString &title, const QString &detail);
    QString displayLabelForPreset(const Preset &preset) const;

    PresetStore *m_store = nullptr;
    DisplayManager *m_displayManager = nullptr;
    QLabel *m_summaryLabel = nullptr;
    QLabel *m_emptyHint = nullptr;
    QTableWidget *m_table = nullptr;
    QPushButton *m_addButton = nullptr;
    QPushButton *m_editButton = nullptr;
    QPushButton *m_deleteButton = nullptr;
};
