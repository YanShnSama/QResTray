#include "core/DisplayManager.h"
#include "core/PresetStore.h"
#include "ui/PresetEditDialog.h"
#include "ui/PresetManagerDialog.h"
#include "ui/SettingsDialog.h"
#include "ui/Theme.h"
#include "ui/ToggleSwitch.h"
#include "ui/TrayApp.h"

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QSystemTrayIcon>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

#include <functional>

namespace {

Preset makePreset(const QString &id, const QString &name, const DisplayInfo &display,
                  int width, int height, int refreshRate)
{
    Preset preset;
    preset.id = id;
    preset.name = name;
    preset.displayIndex = display.index;
    preset.deviceName = display.deviceName;
    preset.width = width;
    preset.height = height;
    preset.refreshRate = refreshRate;
    return preset;
}

bool modeIsUnsupported(const DisplayManager &manager, const ModeRequest &request)
{
    const DisplayInfo *display = manager.resolveTarget(request.deviceName, request.fallbackDisplayIndex);
    if (!display)
        return false;
    for (const DisplayMode &mode : manager.availableModes(display->deviceName)) {
        if (mode.width == request.width && mode.height == request.height
            && mode.refreshRate == request.refreshRate) {
            return false;
        }
    }
    return true;
}

QString buttonTextWithoutMnemonic(QAbstractButton *button)
{
    QString text = button->text();
    text.remove(QLatin1Char('&'));
    return text;
}

// 在随后弹出的模态 QMessageBox 中点击指定文字的按钮。
// 必须在会阻塞进入 exec() 的操作之前调用；singleShot 定时器会在嵌套事件循环里执行。
void scheduleMessageBoxClick(const QString &buttonText)
{
    QTimer::singleShot(0, qApp, [buttonText]() {
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            QMessageBox *box = qobject_cast<QMessageBox *>(widget);
            if (!box || !box->isVisible())
                continue;
            for (QAbstractButton *button : box->buttons()) {
                if (buttonTextWithoutMnemonic(button) == buttonText) {
                    button->click();
                    return;
                }
            }
        }
    });
}

void schedulePresetEdit(std::function<void(PresetEditDialog *)> handler)
{
    QTimer::singleShot(0, qApp, [handler]() {
        for (QWidget *widget : QApplication::topLevelWidgets()) {
            PresetEditDialog *dialog = qobject_cast<PresetEditDialog *>(widget);
            if (dialog && dialog->isVisible()) {
                handler(dialog);
                return;
            }
        }
    });
}

QAction *findPresetAction(QMenu *menu, const QString &textPart)
{
    for (QAction *action : menu->actions()) {
        if (!action->isSeparator() && action->text().contains(textPart))
            return action;
    }
    return nullptr;
}

void selectPresetRow(QTableWidget *table, const QString &presetId, bool restore = false)
{
    const QString wantedKind = restore ? QStringLiteral("restore") : QStringLiteral("preset");
    for (int row = 0; row < table->rowCount(); ++row) {
        const QTableWidgetItem *item = table->item(row, 0);
        if (item && item->data(Qt::UserRole).toString() == presetId
            && item->data(Qt::UserRole + 1).toString() == wantedKind) {
            table->selectRow(row);
            QApplication::processEvents();
            return;
        }
    }
}

bool sameCurrentMode(const DisplayManager &manager, const DisplayInfo &before)
{
    const DisplayInfo *after = manager.resolveTarget(before.deviceName, -1);
    return after && after->width == before.width && after->height == before.height
        && after->refreshRate == before.refreshRate && after->bitsPerPixel == before.bitsPerPixel;
}

} // namespace

class TestUi : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void editDialogUsesSupportedModesAndValidatesName();
    void editDialogHandlesDisconnectedOriginalDisplay();
    void managerDialogTableAndCrud();
    void settingsDialogAndPreferenceBehavior();
    void trayMenuListsPresetsAndHandlesSafeActions();
};

void TestUi::initTestCase()
{
    // 界面测试也应用真实主题，确保 Win11 样式下按钮、对话框和表格仍可完整交互。
    Theme::apply(*qApp);
}

void TestUi::editDialogUsesSupportedModesAndValidatesName()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    DisplayManager manager;
    manager.refresh();
    if (manager.displays().isEmpty())
        QSKIP("当前自动化桌面没有连接活动的 Windows 显示器");

    PresetStore store(dir.filePath(QStringLiteral("presets.json")));
    PresetEditDialog dialog(&store, &manager, nullptr);
    auto *nameEdit = dialog.findChild<QLineEdit *>(QStringLiteral("presetNameEdit"));
    auto *displayCombo = dialog.findChild<QComboBox *>(QStringLiteral("displayCombo"));
    auto *modeCombo = dialog.findChild<QComboBox *>(QStringLiteral("modeCombo"));
    auto *widthSpin = dialog.findChild<QSpinBox *>(QStringLiteral("widthSpin"));
    auto *heightSpin = dialog.findChild<QSpinBox *>(QStringLiteral("heightSpin"));
    auto *refreshSpin = dialog.findChild<QSpinBox *>(QStringLiteral("refreshSpin"));
    auto *supportLabel = dialog.findChild<QLabel *>(QStringLiteral("supportLabel"));
    QVERIFY(nameEdit && displayCombo && modeCombo && widthSpin && heightSpin && refreshSpin && supportLabel);

    QCOMPARE(displayCombo->count(), manager.displays().size());
    const DisplayInfo *selected = manager.resolveTarget(displayCombo->currentData().toString(), -1);
    QVERIFY(selected != nullptr);
    QCOMPARE(widthSpin->value(), selected->width);
    QCOMPARE(heightSpin->value(), selected->height);
    QCOMPARE(refreshSpin->value(), selected->refreshRate);
    QCOMPARE(nameEdit->text(), QStringLiteral("新预设"));
    QVERIFY(nameEdit->maxLength() == PresetLimits::MaxNameLength);

    const QList<DisplayMode> modes = manager.availableModes(selected->deviceName);
    QCOMPARE(modeCombo->count(), modes.size() + 1);
    supportLabel->setText(QString());
    if (!modes.isEmpty()) {
        // 通过 activated 路径选择一个实际枚举到的模式，验证数值框与支持状态同步。
        const int modeIndex = qMin(1, modeCombo->count() - 1);
        modeCombo->setCurrentIndex(modeIndex);
        QVERIFY(QMetaObject::invokeMethod(&dialog, "onModeActivated", Qt::DirectConnection,
                                          Q_ARG(int, modeIndex)));
        const QVariantList values = modeCombo->itemData(modeIndex).toList();
        QCOMPARE(values.size(), 3);
        QCOMPARE(widthSpin->value(), values.at(0).toInt());
        QCOMPARE(heightSpin->value(), values.at(1).toInt());
        QCOMPARE(refreshSpin->value(), values.at(2).toInt());
        QVERIFY(supportLabel->text().contains(QStringLiteral("支持")));
    }

    // 超出显示器枚举结果的值仍允许保存，但必须以橙色警告提示。
    widthSpin->setValue(16384);
    heightSpin->setValue(240);
    refreshSpin->setValue(997);
    QVERIFY2(supportLabel->text().contains(QStringLiteral("未报告支持")), qPrintable(supportLabel->text()));
    QCOMPARE(modeCombo->currentIndex(), 0);

    nameEdit->setText(QStringLiteral("  测试预设  "));
    widthSpin->setValue(selected->width);
    heightSpin->setValue(selected->height);
    refreshSpin->setValue(selected->refreshRate);
    QVERIFY2(supportLabel->text().contains(QStringLiteral("当前就是")), qPrintable(supportLabel->text()));
    dialog.accept();
    QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));

    const Preset preset = dialog.preset();
    QVERIFY(preset.isValid());
    QVERIFY(!preset.id.isEmpty());
    QCOMPARE(preset.name, QStringLiteral("测试预设"));
    QCOMPARE(preset.deviceName, selected->deviceName);
    QCOMPARE(preset.displayIndex, selected->index);
    QCOMPARE(preset.width, selected->width);
    QCOMPARE(preset.height, selected->height);
    QCOMPARE(preset.refreshRate, selected->refreshRate);
}

void TestUi::editDialogHandlesDisconnectedOriginalDisplay()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    DisplayManager manager;
    manager.refresh();
    if (manager.displays().isEmpty())
        QSKIP("当前自动化桌面没有连接活动的 Windows 显示器");

    PresetStore store(dir.filePath(QStringLiteral("presets.json")));
    Preset missing = makePreset(QStringLiteral("old"), QStringLiteral("旧显示器预设"),
                                manager.displays().constFirst(),
                                manager.displays().constFirst().width,
                                manager.displays().constFirst().height,
                                manager.displays().constFirst().refreshRate);
    missing.deviceName = QStringLiteral("\\\\.\\DISPLAY_NOT_THERE");

    PresetEditDialog dialog(&store, &manager, &missing);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog, 2000) || dialog.isVisible());
    auto *notice = dialog.findChild<QLabel *>(QStringLiteral("missingDisplayNotice"));
    auto *nameEdit = dialog.findChild<QLineEdit *>(QStringLiteral("presetNameEdit"));
    QVERIFY(notice && nameEdit);
    QVERIFY(notice->isVisible());
    QVERIFY(notice->text().contains(missing.deviceName));
    QCOMPARE(nameEdit->text(), missing.name); // 原名称仍保留

    dialog.accept();
    QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));
    const Preset updated = dialog.preset();
    QVERIFY(updated.isValid());
    QCOMPARE(updated.id, missing.id);
    QVERIFY(updated.deviceName != missing.deviceName);
    QVERIFY(manager.resolveTarget(updated.deviceName, -1) != nullptr);
    QCOMPARE(updated.deviceName, manager.displays().constFirst().deviceName);
}

void TestUi::managerDialogTableAndCrud()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    DisplayManager manager;
    manager.refresh();
    if (manager.displays().isEmpty())
        QSKIP("当前自动化桌面没有连接活动的 Windows 显示器");
    const DisplayInfo display = manager.displays().constFirst();

    PresetStore store(dir.filePath(QStringLiteral("presets.json")));
    QString error;
    QVERIFY2(store.load(&error), qPrintable(error));
    QVERIFY2(store.ensureRestorePoints(manager.captureRestorePoints(), &error), qPrintable(error));
    Preset first = makePreset(QStringLiteral("p-first"), QStringLiteral("第一条预设"), display,
                              display.width, display.height, display.refreshRate);
    first.deviceName.clear(); // 同时覆盖仅按序号保存/显示的兼容路径
    QVERIFY2(store.addPreset(first, &error), qPrintable(error));

    PresetManagerDialog dialog(&store, &manager);
    dialog.show();
    QVERIFY(QTest::qWaitForWindowExposed(&dialog, 2000) || dialog.isVisible());
    auto *table = dialog.findChild<QTableWidget *>(QStringLiteral("presetsTable"));
    auto *addButton = dialog.findChild<QPushButton *>(QStringLiteral("addPresetButton"));
    auto *editButton = dialog.findChild<QPushButton *>(QStringLiteral("editPresetButton"));
    auto *deleteButton = dialog.findChild<QPushButton *>(QStringLiteral("deletePresetButton"));
    QVERIFY(table && addButton && editButton && deleteButton);

    const int builtInCount = store.restorePoints().size();
    QCOMPARE(table->rowCount(), 1 + builtInCount);
    QCOMPARE(table->columnCount(), 5);
    QCOMPARE(table->item(0, 0)->text(), QStringLiteral("第一条预设"));
    QCOMPARE(table->item(0, 1)->text(), display.label());
    QCOMPARE(table->item(0, 2)->text(), QStringLiteral("%1 × %2").arg(display.width).arg(display.height));
    QCOMPARE(table->item(0, 3)->text(), QStringLiteral("%1 Hz").arg(display.refreshRate));
    QCOMPARE(table->item(0, 4)->text(), QStringLiteral("我的预设"));
    QCOMPARE(table->item(1, 0)->text(), QStringLiteral("恢复默认分辨率"));
    QCOMPARE(table->item(1, 4)->text(), QStringLiteral("恢复点 · 内置"));

    selectPresetRow(table, first.id);
    QVERIFY(addButton->isEnabled());
    QVERIFY(editButton->isEnabled());
    QVERIFY(deleteButton->isEnabled());

    table->selectRow(1); // 内置恢复点：可以选择查看，但不能编辑/删除
    QApplication::processEvents();
    QVERIFY(addButton->isEnabled());
    QVERIFY(!editButton->isEnabled());
    QVERIFY(!deleteButton->isEnabled());

    // 1) 通过“添加...”按钮的处理槽真正走一遍 PresetEditDialog -> PresetStore -> 表格刷新。
    schedulePresetEdit([](PresetEditDialog *editDialog) {
        auto *nameEdit = editDialog->findChild<QLineEdit *>(QStringLiteral("presetNameEdit"));
        auto *saveButton = editDialog->findChild<QPushButton *>(QStringLiteral("savePresetButton"));
        nameEdit->setText(QStringLiteral("界面添加的预设"));
        saveButton->click();
    });
    QVERIFY(QMetaObject::invokeMethod(&dialog, "addPreset", Qt::DirectConnection));
    QCOMPARE(store.presets().size(), 2);
    QCOMPARE(table->rowCount(), 2 + builtInCount);
    const Preset added = store.presets().constLast();
    QCOMPARE(added.name, QStringLiteral("界面添加的预设"));
    QVERIFY(added.isValid());
    QCOMPARE(table->item(1, 0)->text(), added.name);

    // 2) 选中新预设 -> “编辑...” -> 修改名称与刷新率 -> 表格/文件更新。
    selectPresetRow(table, added.id);
    QApplication::processEvents();
    QVERIFY(editButton->isEnabled());
    schedulePresetEdit([](PresetEditDialog *editDialog) {
        auto *nameEdit = editDialog->findChild<QLineEdit *>(QStringLiteral("presetNameEdit"));
        auto *refreshSpin = editDialog->findChild<QSpinBox *>(QStringLiteral("refreshSpin"));
        auto *saveButton = editDialog->findChild<QPushButton *>(QStringLiteral("savePresetButton"));
        nameEdit->setText(QStringLiteral("界面编辑后的预设"));
        refreshSpin->setValue(qMin(PresetLimits::MaxRefreshRate, refreshSpin->value() + 1));
        saveButton->click();
    });
    QVERIFY(QMetaObject::invokeMethod(&dialog, "editSelected", Qt::DirectConnection));
    QVERIFY(store.presetById(added.id).has_value());
    QCOMPARE(store.presetById(added.id)->name, QStringLiteral("界面编辑后的预设"));
    QCOMPARE(store.presetById(added.id)->refreshRate,
             qMin(PresetLimits::MaxRefreshRate, added.refreshRate + 1));
    QCOMPARE(table->item(1, 0)->text(), QStringLiteral("界面编辑后的预设"));
    QCOMPARE(table->item(1, 3)->text(),
             QStringLiteral("%1 Hz").arg(qMin(PresetLimits::MaxRefreshRate, added.refreshRate + 1)));

    // 3) “删除” -> 确认框 -> 只移除该用户预设，内置恢复点不受影响。
    selectPresetRow(table, added.id);
    QApplication::processEvents();
    scheduleMessageBoxClick(QStringLiteral("删除"));
    QVERIFY(QMetaObject::invokeMethod(&dialog, "deleteSelected", Qt::DirectConnection));
    QCOMPARE(store.presets().size(), 1);
    QCOMPARE(store.presets().constFirst().id, first.id);
    QVERIFY(!store.presetById(added.id).has_value());
    QCOMPARE(table->rowCount(), 1 + builtInCount);
    QCOMPARE(table->item(1, 0)->text(), QStringLiteral("恢复默认分辨率"));

    // 创建/编辑/删除分别由 QSaveFile 写入，重新加载确认不是只改了内存表格。
    PresetStore reloaded(store.filePath());
    QVERIFY2(reloaded.load(&error), qPrintable(error));
    QCOMPARE(reloaded.presets().size(), 1);
    QCOMPARE(reloaded.presets().constFirst().name, first.name);
    QCOMPARE(reloaded.restorePoints().size(), builtInCount);
}

void TestUi::settingsDialogAndPreferenceBehavior()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    DisplayManager manager;
    manager.refresh();
    if (manager.displays().isEmpty())
        QSKIP("当前自动化桌面没有连接活动的 Windows 显示器");
    const DisplayInfo display = manager.displays().constFirst();

    PresetStore store(dir.filePath(QStringLiteral("presets.json")));
    QString error;
    QVERIFY2(store.load(&error), qPrintable(error));
    QVERIFY2(store.ensureRestorePoints(manager.captureRestorePoints(), &error), qPrintable(error));
    Preset current = makePreset(QStringLiteral("quick"), QStringLiteral("快速切换"), display,
                                display.width, display.height, display.refreshRate);
    QVERIFY2(store.addPreset(current, &error), qPrintable(error));

    // 1) 设置窗口初始反映配置默认值，并通过“保存设置”把两个开关都写为关闭。
    {
        SettingsDialog dialog(&store);
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog, 2000) || dialog.isVisible());
        auto *confirmSwitch = dialog.findChild<ToggleSwitch *>(QStringLiteral("confirmSwitch"));
        auto *notificationsSwitch = dialog.findChild<ToggleSwitch *>(QStringLiteral("notificationsSwitch"));
        auto *saveButton = dialog.findChild<QPushButton *>(QStringLiteral("saveSettingsButton"));
        QVERIFY(confirmSwitch && notificationsSwitch && saveButton);
        QVERIFY(confirmSwitch->isCheckable());
        QVERIFY(confirmSwitch->isChecked());
        QVERIFY(notificationsSwitch->isChecked());
        QCOMPARE(confirmSwitch->size(), QSize(48, 28));

        confirmSwitch->click(); // 模拟用户点击 Win11 开关
        notificationsSwitch->click();
        QVERIFY(!confirmSwitch->isChecked());
        QVERIFY(!notificationsSwitch->isChecked());
        saveButton->click();
        QCOMPARE(dialog.result(), static_cast<int>(QDialog::Accepted));
        QVERIFY(!store.settings().confirmBeforeSwitch);
        QVERIFY(!store.settings().showNotifications);

        PresetStore reloaded(store.filePath());
        QVERIFY2(reloaded.load(&error), qPrintable(error));
        QVERIFY(!reloaded.settings().confirmBeforeSwitch);
        QVERIFY(!reloaded.settings().showNotifications);
    }

    // 2) 再次打开时回填上次保存的状态；取消不会修改配置。
    {
        SettingsDialog dialog(&store);
        dialog.show();
        QVERIFY(QTest::qWaitForWindowExposed(&dialog, 2000) || dialog.isVisible());
        auto *confirmSwitch = dialog.findChild<ToggleSwitch *>(QStringLiteral("confirmSwitch"));
        auto *notificationsSwitch = dialog.findChild<ToggleSwitch *>(QStringLiteral("notificationsSwitch"));
        auto *cancelButton = dialog.findChild<QPushButton *>(QStringLiteral("cancelSettingsButton"));
        QVERIFY(confirmSwitch && notificationsSwitch && cancelButton);
        QVERIFY(!confirmSwitch->isChecked());
        QVERIFY(!notificationsSwitch->isChecked());
        confirmSwitch->click(); // 修改后点取消，不应写回配置
        cancelButton->click();
        QCOMPARE(dialog.result(), static_cast<int>(QDialog::Rejected));
        QVERIFY(!store.settings().confirmBeforeSwitch);
        QVERIFY(!store.settings().showNotifications);
    }

    // 3) 关闭确认后，点击预设应直接执行；此时通知也关闭，不会阻塞在确认框上。
    TrayApp tray(&manager, &store);
    QVERIFY(QMetaObject::invokeMethod(&tray, "rebuildMenu", Qt::DirectConnection));
    auto *trayIcon = tray.findChild<QSystemTrayIcon *>(QStringLiteral("trayIcon"));
    QVERIFY(trayIcon != nullptr);
    QMenu *menu = trayIcon->contextMenu();
    QVERIFY(menu != nullptr);
    QAction *settingsAction = menu->findChild<QAction *>(QStringLiteral("settingsAction"));
    QVERIFY2(settingsAction, "托盘菜单应提供“设置…”入口");
    QAction *currentAction = findPresetAction(menu, QStringLiteral("快速切换"));
    QVERIFY(currentAction != nullptr);
    currentAction->trigger(); // 无确认框：如果仍弹确认框，此测试会阻塞至超时
    QVERIFY(sameCurrentMode(manager, display));
    QVERIFY(!store.settings().confirmBeforeSwitch);
    QVERIFY(!store.settings().showNotifications);
}

void TestUi::trayMenuListsPresetsAndHandlesSafeActions()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    DisplayManager manager;
    manager.refresh();
    if (manager.displays().isEmpty())
        QSKIP("当前自动化桌面没有连接活动的 Windows 显示器");
    const DisplayInfo firstDisplay = manager.displays().constFirst();

    PresetStore store(dir.filePath(QStringLiteral("presets.json")));
    QString error;
    QVERIFY2(store.load(&error), qPrintable(error));
    QVERIFY2(store.ensureRestorePoints(manager.captureRestorePoints(), &error), qPrintable(error));

    TrayApp tray(&manager, &store);
    QVERIFY(QMetaObject::invokeMethod(&tray, "rebuildMenu", Qt::DirectConnection));
    auto *trayIcon = tray.findChild<QSystemTrayIcon *>(QStringLiteral("trayIcon"));
    QVERIFY(trayIcon != nullptr);
    QMenu *menu = trayIcon->contextMenu();
    QVERIFY(menu != nullptr);

    // 空列表应显示禁用的占位项，同时恢复默认、添加、管理、退出入口始终存在。
    QVERIFY(!menu->actions().isEmpty());
    QCOMPARE(menu->actions().constFirst()->text(), QStringLiteral("暂无预设"));
    QVERIFY(!menu->actions().constFirst()->isEnabled());
    QVERIFY(menu->findChild<QAction *>(QStringLiteral("addPresetAction")));
    QVERIFY(menu->findChild<QAction *>(QStringLiteral("managePresetsAction")));
    QVERIFY(menu->findChild<QAction *>(QStringLiteral("exitAction")));
    QVERIFY(menu->findChild<QAction *>(QStringLiteral("restoreDefaultAction"))
            || menu->findChild<QAction *>(QStringLiteral("restoreAllDisplaysAction")));

    // 当前模式预设：安全走“确认 -> 已处于目标模式 -> 成功提示”的完整路径，不调用切换 API。
    Preset current = makePreset(QStringLiteral("current"), QStringLiteral("工作 & 1080p"), firstDisplay,
                                firstDisplay.width, firstDisplay.height, firstDisplay.refreshRate);
    QVERIFY2(store.addPreset(current, &error), qPrintable(error));
    QVERIFY(modeIsUnsupported(manager, ModeRequest{firstDisplay.deviceName, firstDisplay.index, 16384, 240, 997}));
    Preset unsupported = makePreset(QStringLiteral("unsupported"), QStringLiteral("不受支持的模式"), firstDisplay,
                                    16384, 240, 997);
    QVERIFY2(store.addPreset(unsupported, &error), qPrintable(error));

    // store.addPreset 会通过 changed() 立即重建菜单；每次触发前重新查找 QAction，
    // 不保留上一次菜单构建中的指针（旧 QAction 已被 QMenu::clear() 删除）。
    QAction *currentAction = findPresetAction(menu, QStringLiteral("工作 && 1080p"));
    QVERIFY2(currentAction, "菜单应转义用户名称中的 &，并在预设添加后自动重新加载");
    QVERIFY(currentAction->text().contains(firstDisplay.modeText()));
    scheduleMessageBoxClick(QStringLiteral("切换"));
    currentAction->trigger();
    QVERIFY(sameCurrentMode(manager, firstDisplay));

    // 不支持的模式同样先确认，再走失败气泡路径；由于没有枚举匹配，不会调用系统切换。
    QAction *unsupportedAction = findPresetAction(menu, QStringLiteral("不受支持的模式"));
    QVERIFY(unsupportedAction != nullptr);
    scheduleMessageBoxClick(QStringLiteral("切换"));
    unsupportedAction->trigger();
    QVERIFY(sameCurrentMode(manager, firstDisplay));

    // 指向已断开设备的预设：不需要显示确认框，直接给出切换失败，不回退到同序号显示器。
    Preset missing = current;
    missing.id = QStringLiteral("missing");
    missing.name = QStringLiteral("已断开的目标");
    missing.deviceName = QStringLiteral("\\\\.\\DISPLAY_NOT_THERE");
    QVERIFY2(store.addPreset(missing, &error), qPrintable(error));
    QAction *missingAction = findPresetAction(menu, QStringLiteral("已断开的目标"));
    QVERIFY(missingAction != nullptr);
    missingAction->trigger(); // 不应弹出确认框或阻塞
    QVERIFY(sameCurrentMode(manager, firstDisplay));

    // 恢复默认：测试中捕获的恢复点就是当前模式，因此安全地走无操作成功路径。
    QAction *restoreAction = menu->findChild<QAction *>(QStringLiteral("restoreDefaultAction"));
    if (!restoreAction)
        restoreAction = menu->findChild<QAction *>(QStringLiteral("restoreAllDisplaysAction"));
    QVERIFY(restoreAction != nullptr);
    scheduleMessageBoxClick(QStringLiteral("恢复"));
    restoreAction->trigger();
    QVERIFY(sameCurrentMode(manager, firstDisplay));
    QCOMPARE(store.presets().size(), 3);
    QCOMPARE(store.restorePoints().size(), manager.displays().size());
}

QTEST_MAIN(TestUi)
#include "test_ui.moc"
