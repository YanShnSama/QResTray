#pragma once

#include "../core/DisplayManager.h"

#include <QObject>
#include <QString>
#include <QStringList>

class QAction;
class QMenu;
class QSystemTrayIcon;
class QTimer;
class PresetStore;
struct Preset;

// 系统托盘应用的全部交互入口。
//
// 程序没有主窗口：托盘图标和 QMenu 是常驻 UI，只有确认框、添加/编辑框、
// 管理对话框会在用户操作时作为临时弹窗出现。
class TrayApp : public QObject
{
    Q_OBJECT

public:
    TrayApp(DisplayManager *displayManager, PresetStore *store, QObject *parent = nullptr);
    ~TrayApp() override;

    // 显示托盘图标、登记恢复点、启动显示器变化检测，并安排启动提示气泡。
    void start();

private slots:
    void rebuildMenu();
    void checkDisplayChanges();
    void openAddPreset();
    void openManager();
    void openSettings();

private:
    void requestPresetSwitch(const QString &id);
    void requestRestoreDefaults(const QStringList &deviceNames, bool allDisplays);
    void notify(const QString &title, const QString &message, bool warning);
    void showStorageError(const QString &title, const QString &detail);
    QString targetLabelForPreset(const Preset &preset) const;
    QString displaySignature() const;
    static QString menuSafe(const QString &text);
    static QString ensurePunctuation(QString text);

    DisplayManager *m_displayManager = nullptr;
    PresetStore *m_store = nullptr;
    QSystemTrayIcon *m_tray = nullptr;
    QMenu *m_menu = nullptr;
    QTimer *m_watchTimer = nullptr;
};
