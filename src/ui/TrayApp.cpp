#include "TrayApp.h"

#include "../core/PresetStore.h"
#include "PresetEditDialog.h"
#include "PresetManagerDialog.h"
#include "SettingsDialog.h"
#include "Theme.h"

#include <QAction>
#include <QApplication>
#include <QColor>
#include <QCursor>
#include <QGraphicsDropShadowEffect>
#include <QIcon>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSystemTrayIcon>
#include <QTimer>

#include <utility>

namespace {

QString confirmButtonText(bool restore)
{
    return QCoreApplication::translate("TrayApp", restore ? "恢复" : "切换");
}

} // namespace

TrayApp::TrayApp(DisplayManager *displayManager, PresetStore *store, QObject *parent)
    : QObject(parent)
    , m_displayManager(displayManager)
    , m_store(store)
{
    m_tray = new QSystemTrayIcon(this);
    m_tray->setObjectName(QStringLiteral("trayIcon"));
    m_tray->setIcon(QIcon(QStringLiteral(":/icons/app.ico")));
    m_tray->setToolTip(tr("QRes Tray — 显示模式快捷切换"));

    m_menu = new QMenu;
    m_menu->setToolTipsVisible(true);
    // Win11 风格圆角浮层：透明顶级窗口 + 自绘阴影，避免系统方框背景露出。
    m_menu->setAttribute(Qt::WA_TranslucentBackground, true);
    auto *menuShadow = new QGraphicsDropShadowEffect(m_menu);
    menuShadow->setBlurRadius(28.0);
    menuShadow->setOffset(0.0, 8.0);
    menuShadow->setColor(QColor(0, 0, 0, 55));
    m_menu->setGraphicsEffect(menuShadow);
    Theme::polishWindow(m_menu);
    m_tray->setContextMenu(m_menu);

    m_watchTimer = new QTimer(this);
    m_watchTimer->setInterval(5000);

    // 左键单击也弹出同一个菜单；Windows 上的右键菜单由 QSystemTrayIcon 自动处理。
    connect(m_tray, &QSystemTrayIcon::activated, this,
            [this](QSystemTrayIcon::ActivationReason reason) {
                if (reason == QSystemTrayIcon::Trigger)
                    m_menu->popup(QCursor::pos());
            });
    connect(m_watchTimer, &QTimer::timeout, this, &TrayApp::checkDisplayChanges);
    connect(m_store, &PresetStore::changed, this, &TrayApp::rebuildMenu);
}

TrayApp::~TrayApp()
{
    if (m_tray)
        m_tray->hide();
    delete m_menu;
    m_menu = nullptr;
}

void TrayApp::start()
{
    // 首次见到某台显示器时，将其当前模式持久化为“恢复默认分辨率”的基准。
    QString restoreError;
    const bool restorePointsSaved =
        m_store->ensureRestorePoints(m_displayManager->captureRestorePoints(), &restoreError);
    const QString loadNotice = m_store->loadNotice();

    m_tray->show();
    m_watchTimer->start();
    rebuildMenu();

    if (!loadNotice.isEmpty() || !restorePointsSaved) {
        // 等事件循环启动后再发气泡，确保主窗口没有出现时 Explorer 也能接收通知。
        QTimer::singleShot(0, this, [this, loadNotice, restorePointsSaved, restoreError]() {
            if (!loadNotice.isEmpty())
                notify(tr("配置文件提示"), loadNotice, true);
            if (!restorePointsSaved) {
                notify(tr("无法保存恢复点"),
                       ensurePunctuation(restoreError)
                           + tr(" 程序仍可使用，但恢复默认分辨率可能不完整。"),
                       true);
            }
        });
    }
}

QString TrayApp::menuSafe(const QString &text)
{
    // QAction 把 & 当作助记符前缀；用户名称里的 & 必须写成 && 才会原样显示。
    QString safe = text;
    safe.replace(QLatin1Char('&'), QStringLiteral("&&"));
    safe.replace(QLatin1Char('\t'), QLatin1Char(' '));
    safe.replace(QLatin1Char('\n'), QLatin1Char(' '));
    safe.replace(QLatin1Char('\r'), QLatin1Char(' '));
    return safe;
}

QString TrayApp::ensurePunctuation(QString text)
{
    text = text.trimmed();
    if (!text.isEmpty() && !text.endsWith(QChar(0x3002)) && !text.endsWith(QLatin1Char('.')))
        text += QChar(0x3002);
    return text;
}

QString TrayApp::targetLabelForPreset(const Preset &preset) const
{
    const DisplayInfo *display = m_displayManager->resolveTarget(preset.deviceName, preset.displayIndex);
    if (display)
        return display->label();
    const QString ordinal = tr("显示器 %1").arg(preset.displayIndex + 1);
    return preset.deviceName.isEmpty() ? tr("%1（未找到）").arg(ordinal)
                                       : tr("%1（未连接）").arg(ordinal);
}

void TrayApp::rebuildMenu()
{
    m_menu->clear();

    const QList<Preset> presets = m_store->presets();
    if (presets.isEmpty()) {
        QAction *empty = m_menu->addAction(tr("暂无预设"));
        empty->setEnabled(false);
    } else {
        // 每次重建都直接为每条预设添加一个可点击 QAction；菜单不保留旧条目。
        for (const Preset &preset : presets) {
            const DisplayInfo *display = m_displayManager->resolveTarget(preset.deviceName, preset.displayIndex);
            const QString text = tr("%1  —  %2 · %3")
                                     .arg(menuSafe(preset.name), targetLabelForPreset(preset), preset.modeText());
            QAction *action = m_menu->addAction(text);
            action->setToolTip(display
                                   ? tr("目标：%1\n设备名：%2").arg(display->label(), display->deviceName)
                                   : tr("目标显示器当前不可用"));
            const QString presetId = preset.id;
            connect(action, &QAction::triggered, this,
                    [this, presetId]() { requestPresetSwitch(presetId); });
        }
    }

    m_menu->addSeparator();

    // 只列出当前已连接且存在恢复点的显示器；断开的恢复点仍保存在 JSON 里。
    struct RestoreEntry {
        DisplayInfo display;
        RestorePoint point;
    };
    QList<RestoreEntry> restoreEntries;
    for (const DisplayInfo &display : m_displayManager->displays()) {
        const RestorePoint *point = m_store->restorePointForDevice(display.deviceName);
        if (point) {
            RestoreEntry entry;
            entry.display = display;
            entry.point = *point;
            restoreEntries.append(entry);
        }
    }

    if (restoreEntries.isEmpty()) {
        QAction *none = m_menu->addAction(tr("恢复默认分辨率（暂无可用恢复点）"));
        none->setEnabled(false);
    } else if (restoreEntries.size() == 1) {
        const RestoreEntry &entry = restoreEntries.constFirst();
        QAction *restore = m_menu->addAction(
            tr("恢复默认分辨率  —  %1 · %2").arg(entry.display.label(), entry.point.modeText()));
        restore->setObjectName(QStringLiteral("restoreDefaultAction"));
        restore->setToolTip(tr("切回首次识别该显示器时记录的模式"));
        connect(restore, &QAction::triggered, this, [this, deviceName = entry.display.deviceName]() {
            requestRestoreDefaults(QStringList{deviceName}, false);
        });
    } else {
        QMenu *restoreMenu = m_menu->addMenu(tr("恢复默认分辨率"));
        QAction *restoreAll = restoreMenu->addAction(tr("全部显示器（%1 台）").arg(restoreEntries.size()));
        restoreAll->setObjectName(QStringLiteral("restoreAllDisplaysAction"));
        connect(restoreAll, &QAction::triggered, this,
                [this]() { requestRestoreDefaults(QStringList(), true); });
        restoreMenu->addSeparator();
        for (const RestoreEntry &entry : std::as_const(restoreEntries)) {
            QAction *restore = restoreMenu->addAction(
                tr("%1 · %2").arg(entry.display.label(), entry.point.modeText()));
            restore->setObjectName(QStringLiteral("restoreDisplayAction"));
            connect(restore, &QAction::triggered, this,
                    [this, deviceName = entry.display.deviceName]() {
                        requestRestoreDefaults(QStringList{deviceName}, false);
                    });
        }
    }

    m_menu->addSeparator();
    QAction *addAction = m_menu->addAction(tr("添加预设…"));
    addAction->setObjectName(QStringLiteral("addPresetAction"));
    connect(addAction, &QAction::triggered, this, &TrayApp::openAddPreset);
    QAction *manageAction = m_menu->addAction(tr("管理预设…"));
    manageAction->setObjectName(QStringLiteral("managePresetsAction"));
    connect(manageAction, &QAction::triggered, this, &TrayApp::openManager);
    QAction *settingsAction = m_menu->addAction(tr("设置…"));
    settingsAction->setObjectName(QStringLiteral("settingsAction"));
    connect(settingsAction, &QAction::triggered, this, &TrayApp::openSettings);
    m_menu->addSeparator();
    QAction *exitAction = m_menu->addAction(tr("退出"));
    exitAction->setObjectName(QStringLiteral("exitAction"));
    connect(exitAction, &QAction::triggered, this, []() {
        QCoreApplication::quit();
    });
}

void TrayApp::notify(const QString &title, const QString &message, bool warning)
{
    // 用户在“设置”中关闭系统通知后，所有托盘气泡都不再发送（切换本身仍照常执行）。
    if (!m_store->settings().showNotifications)
        return;

    // Windows 的托盘通知正文上限为 256 个字符；留出余量并保证主要错误原因在前。
    QString body = message.trimmed();
    if (body.size() > 245)
        body = body.left(244) + QChar(0x2026);
    m_tray->showMessage(title, body,
                        warning ? QSystemTrayIcon::Warning : QSystemTrayIcon::Information,
                        6000);
}

void TrayApp::showStorageError(const QString &title, const QString &detail)
{
    QMessageBox box(QMessageBox::Critical, title, detail, QMessageBox::Ok, nullptr);
    box.setTextFormat(Qt::PlainText);
    if (QPushButton *okButton = qobject_cast<QPushButton *>(box.button(QMessageBox::Ok))) {
        okButton->setText(tr("确定"));
        Theme::setButtonKind(okButton, "primary");
    }
    Theme::prepareMessageBox(&box);
    box.exec();
}

void TrayApp::requestPresetSwitch(const QString &id)
{
    const std::optional<Preset> preset = m_store->presetById(id);
    if (!preset) {
        rebuildMenu();
        return;
    }

    ModeRequest request;
    request.deviceName = preset->deviceName;
    request.fallbackDisplayIndex = preset->displayIndex;
    request.width = preset->width;
    request.height = preset->height;
    request.refreshRate = preset->refreshRate;

    const DisplayInfo *target = m_displayManager->resolveTarget(preset->deviceName, preset->displayIndex);
    if (!target) {
        // 目标已断开时不显示没有意义的确认框，直接走统一的失败提示。
        const SwitchResult result = m_displayManager->applyMode(request);
        rebuildMenu();
        notify(tr("切换失败"), ensurePunctuation(result.message) + tr("显示设置未更改。"), true);
        return;
    }

    // 关闭“切换前确认”时直接执行；已经处于目标模式时同样不需要确认。
    if (m_store->settings().confirmBeforeSwitch) {
        const QString currentMode = target->modeText();
        const bool alreadyCurrent = target->width == preset->width && target->height == preset->height
            && target->refreshRate == preset->refreshRate;

        QMessageBox box(QMessageBox::Question, tr("确认切换显示模式"),
                        alreadyCurrent
                            ? tr("%1 当前已经是 %2。").arg(target->label(), preset->modeText())
                            : tr("将%1从 %2 切换为 %3？")
                                  .arg(target->label(), currentMode, preset->modeText()),
                        QMessageBox::NoButton, nullptr);
        box.setTextFormat(Qt::PlainText);
        QString detail = tr("预设：%1\n\n").arg(preset->name);
        if (alreadyCurrent)
            detail += tr("确认后不会更改显示设置。");
        else
            detail += tr("切换立即生效，使用临时显示模式（CDS_FULLSCREEN）；注销或重启 Windows 后不会保留。\n\n如果新画面不可用，可在 Windows 显示设置中恢复，或使用“恢复默认分辨率”。");
        box.setInformativeText(detail);
        QPushButton *confirm = box.addButton(confirmButtonText(false), QMessageBox::AcceptRole);
        QPushButton *cancel = box.addButton(tr("取消"), QMessageBox::RejectRole);
        Theme::setButtonKind(confirm, "primary");
        Theme::setButtonKind(cancel, "secondary");
        box.setDefaultButton(cancel);
        Theme::prepareMessageBox(&box);
        box.exec();
        if (box.clickedButton() != confirm)
            return;
    }

    const SwitchResult result = m_displayManager->applyMode(request);
    rebuildMenu();
    if (result.ok) {
        QString message = ensurePunctuation(result.message);
        if (!result.alreadyCurrent)
            message += tr(" 这是临时模式，注销或重启 Windows 后不会保留。");
        notify(tr("切换成功"), message, false);
    } else {
        const QString title = result.error == SwitchError::ModeNotSupported
            ? tr("该显示模式不受支持") : tr("切换失败");
        notify(title, ensurePunctuation(result.message) + tr("显示设置未更改。"), true);
    }
}

void TrayApp::requestRestoreDefaults(const QStringList &deviceNames, bool allDisplays)
{
    struct RestoreEntry {
        DisplayInfo display;
        RestorePoint point;
    };
    QList<RestoreEntry> entries;
    QStringList missing;

    if (allDisplays) {
        for (const DisplayInfo &display : m_displayManager->displays()) {
            const RestorePoint *point = m_store->restorePointForDevice(display.deviceName);
            if (!point) {
                missing.append(tr("%1 没有恢复点").arg(display.label()));
                continue;
            }
            RestoreEntry entry;
            entry.display = display;
            entry.point = *point;
            entries.append(entry);
        }
    } else {
        for (const QString &deviceName : deviceNames) {
            const DisplayInfo *display = m_displayManager->resolveTarget(deviceName, -1);
            if (!display) {
                missing.append(tr("%1 当前未连接").arg(deviceName));
                continue;
            }
            const RestorePoint *point = m_store->restorePointForDevice(display->deviceName);
            if (!point) {
                missing.append(tr("%1 没有恢复点").arg(display->label()));
                continue;
            }
            RestoreEntry entry;
            entry.display = *display;
            entry.point = *point;
            entries.append(entry);
        }
    }

    if (!missing.isEmpty()) {
        notify(tr("切换失败"),
               ensurePunctuation(tr("无法恢复默认分辨率：%1").arg(missing.join(QStringLiteral("；"))))
                   + tr("显示设置未更改。"),
               true);
        rebuildMenu();
        return;
    }
    if (entries.isEmpty()) {
        notify(tr("切换失败"), tr("没有可以恢复的显示器。"), true);
        rebuildMenu();
        return;
    }

    // 关闭“切换前确认”时直接恢复，不再弹出确认框。
    if (m_store->settings().confirmBeforeSwitch) {
        QString question;
        QString detail;
        if (entries.size() == 1) {
            const RestoreEntry &entry = entries.constFirst();
            const bool already = entry.display.width == entry.point.width
                && entry.display.height == entry.point.height
                && entry.display.refreshRate == entry.point.refreshRate;
            question = already
                ? tr("%1 当前已经是默认分辨率 %2。").arg(entry.display.label(), entry.point.modeText())
                : tr("将%1从 %2 恢复为默认分辨率 %3？")
                      .arg(entry.display.label(), entry.display.modeText(), entry.point.modeText());
            detail = tr("“恢复默认分辨率”是首次识别该显示器时记录的模式。\n\n");
            detail += already ? tr("确认后不会更改显示设置。")
                              : tr("恢复立即生效，使用临时显示模式（CDS_FULLSCREEN）；注销或重启 Windows 后不会保留。");
        } else {
            question = tr("将 %1 台显示器恢复到各自的默认分辨率？").arg(entries.size());
            QStringList changes;
            for (const RestoreEntry &entry : std::as_const(entries)) {
                changes.append(tr("• %1：%2 → %3")
                                   .arg(entry.display.label(), entry.display.modeText(), entry.point.modeText()));
            }
            detail = changes.join(QLatin1Char('\n'))
                + tr("\n\n恢复点是首次识别各显示器时记录的模式。恢复会一起应用；如果其中一台失败，已切换的显示器会自动回滚。\n\n切换使用临时模式（CDS_FULLSCREEN），注销或重启 Windows 后不会保留。");
        }

        QMessageBox box(QMessageBox::Question, tr("确认恢复默认分辨率"), question, QMessageBox::NoButton, nullptr);
        box.setTextFormat(Qt::PlainText);
        box.setInformativeText(detail);
        QPushButton *confirm = box.addButton(confirmButtonText(true), QMessageBox::AcceptRole);
        QPushButton *cancel = box.addButton(tr("取消"), QMessageBox::RejectRole);
        Theme::setButtonKind(confirm, "primary");
        Theme::setButtonKind(cancel, "secondary");
        box.setDefaultButton(cancel);
        Theme::prepareMessageBox(&box);
        box.exec();
        if (box.clickedButton() != confirm)
            return;
    }

    QList<ModeRequest> requests;
    for (const RestoreEntry &entry : std::as_const(entries)) {
        ModeRequest request;
        request.deviceName = entry.point.deviceName;
        request.fallbackDisplayIndex = entry.point.displayIndex;
        request.width = entry.point.width;
        request.height = entry.point.height;
        request.refreshRate = entry.point.refreshRate;
        requests.append(request);
    }

    if (requests.size() == 1) {
        const RestoreEntry &entry = entries.constFirst();
        const SwitchResult result = m_displayManager->applyMode(requests.constFirst());
        rebuildMenu();
        if (result.ok) {
            QString message = result.alreadyCurrent
                ? tr("%1 已处于默认分辨率 %2，无需切换。").arg(entry.display.label(), entry.point.modeText())
                : tr("%1 已恢复为默认分辨率 %2。").arg(entry.display.label(), entry.point.modeText());
            if (!result.alreadyCurrent)
                message += tr(" 这是临时模式，注销或重启 Windows 后不会保留。");
            notify(tr("切换成功"), message, false);
        } else {
            const QString title = result.error == SwitchError::ModeNotSupported
                ? tr("该显示模式不受支持") : tr("切换失败");
            notify(title, ensurePunctuation(result.message) + tr("显示设置未更改。"), true);
        }
        return;
    }

    const BatchSwitchResult batch = m_displayManager->applyModes(requests);
    rebuildMenu();
    if (batch.ok) {
        bool allAlreadyCurrent = true;
        for (const SwitchResult &result : batch.results) {
            if (!result.alreadyCurrent) {
                allAlreadyCurrent = false;
                break;
            }
        }
        QString message = allAlreadyCurrent
            ? tr("所有显示器原本就处于默认分辨率，无需切换。")
            : tr("已恢复全部 %1 台显示器的默认分辨率。").arg(requests.size());
        if (!allAlreadyCurrent)
            message += tr(" 这是临时模式，注销或重启 Windows 后不会保留。");
        notify(tr("切换成功"), message, false);
        return;
    }

    SwitchError failure = SwitchError::ChangeFailed;
    for (const SwitchResult &result : batch.results) {
        // 预校验失败时，排在前面的请求可能尚未处理（ok=false、error=None）；
        // 真正的失败项带有具体的 SwitchError，应优先用它决定气泡标题。
        if (!result.ok && result.error != SwitchError::None) {
            failure = result.error;
            break;
        }
    }
    const QString title = failure == SwitchError::ModeNotSupported
        ? tr("该显示模式不受支持") : tr("切换失败");
    QString message = ensurePunctuation(batch.message.isEmpty() ? tr("恢复默认分辨率失败") : batch.message);
    if (batch.rolledBack)
        message += tr("显示设置未更改。");
    notify(title, message, true);
}

QString TrayApp::displaySignature() const
{
    QStringList lines;
    for (const DisplayInfo &display : m_displayManager->displays()) {
        lines.append(QStringLiteral("%1|%2|%3|%4|%5|%6|%7|%8|%9|%10|%11")
                         .arg(display.index)
                         .arg(display.deviceName)
                         .arg(display.width)
                         .arg(display.height)
                         .arg(display.refreshRate)
                         .arg(display.bitsPerPixel)
                         .arg(display.position.x())
                         .arg(display.position.y())
                         .arg(display.primary ? 1 : 0)
                         .arg(display.adapterName)
                         .arg(display.monitorName));
    }
    return lines.join(QLatin1Char('\n'));
}

void TrayApp::checkDisplayChanges()
{
    const QString before = displaySignature();
    m_displayManager->refresh();
    const QString after = displaySignature();
    if (before == after)
        return;

    // 新接入的显示器取得恢复点；枚举序号变化时更新旧恢复点的序号。
    QString error;
    if (!m_store->ensureRestorePoints(m_displayManager->captureRestorePoints(), &error))
        notify(tr("无法保存恢复点"), ensurePunctuation(error) + tr(" 恢复默认分辨率可能不完整。"), true);
    rebuildMenu();
}

void TrayApp::openAddPreset()
{
    PresetEditDialog dialog(m_store, m_displayManager, nullptr, nullptr);
    if (dialog.exec() != QDialog::Accepted)
        return;

    const Preset preset = dialog.preset();
    QString error;
    if (!m_store->addPreset(preset, &error))
        showStorageError(tr("无法保存预设"), error);
}

void TrayApp::openManager()
{
    PresetManagerDialog dialog(m_store, m_displayManager, nullptr);
    dialog.exec();
    rebuildMenu();
}

void TrayApp::openSettings()
{
    // 开关在对话框内直接写入 PresetStore；关闭后，下次点击预设/恢复项立即按新设置执行。
    SettingsDialog dialog(m_store, nullptr);
    dialog.exec();
    rebuildMenu();
}
