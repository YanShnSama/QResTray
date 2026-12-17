#include "SettingsDialog.h"

#include "../core/PresetStore.h"
#include "Theme.h"
#include "ToggleSwitch.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>

namespace {

QLabel *makeLabel(const QString &text, const QString &objectName, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setObjectName(objectName);
    label->setTextFormat(Qt::PlainText);
    return label;
}

QWidget *createSettingRow(const QString &title, const QString &description,
                          ToggleSwitch *toggle, QWidget *parent)
{
    auto *row = new QWidget(parent);
    row->setObjectName(QStringLiteral("settingRow"));
    auto *layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(18);

    auto *textLayout = new QVBoxLayout;
    textLayout->setSpacing(4);
    auto *titleLabel = makeLabel(title, QStringLiteral("settingTitle"), row);
    auto *descriptionLabel = makeLabel(description, QStringLiteral("settingDescription"), row);
    descriptionLabel->setWordWrap(true);
    textLayout->addWidget(titleLabel);
    textLayout->addWidget(descriptionLabel);
    layout->addLayout(textLayout, 1);
    layout->addWidget(toggle, 0, Qt::AlignVCenter);
    return row;
}

} // namespace

SettingsDialog::SettingsDialog(PresetStore *store, QWidget *parent)
    : QDialog(parent)
    , m_store(store)
{
    setModal(true);
    setObjectName(QStringLiteral("settingsDialog"));
    setWindowTitle(tr("设置"));
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    setMinimumWidth(600);

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(24, 22, 24, 20);
    rootLayout->setSpacing(14);

    // ---- 头部 ----
    auto *headerLayout = new QHBoxLayout;
    headerLayout->setSpacing(14);
    auto *iconLabel = new QLabel(this);
    iconLabel->setObjectName(QStringLiteral("brandIcon"));
    iconLabel->setFixedSize(50, 50);
    iconLabel->setAlignment(Qt::AlignCenter);
    iconLabel->setPixmap(Theme::appPixmap(46));
    headerLayout->addWidget(iconLabel, 0, Qt::AlignTop);

    auto *titleLayout = new QVBoxLayout;
    titleLayout->setSpacing(3);
    auto *titleLabel = makeLabel(tr("设置"), QStringLiteral("dialogTitle"), this);
    auto *subtitleLabel = makeLabel(tr("自定义切换前的确认和结果通知方式。"),
                                    QStringLiteral("dialogSubtitle"), this);
    subtitleLabel->setWordWrap(true);
    titleLayout->addWidget(titleLabel);
    titleLayout->addWidget(subtitleLabel);
    titleLayout->addStretch(1);
    headerLayout->addLayout(titleLayout, 1);
    rootLayout->addLayout(headerLayout);

    // ---- 开关卡片 ----
    auto *card = new QFrame(this);
    card->setObjectName(QStringLiteral("card"));
    auto *cardLayout = new QVBoxLayout(card);
    cardLayout->setContentsMargins(20, 16, 20, 18);
    cardLayout->setSpacing(14);
    cardLayout->addWidget(makeLabel(tr("切换与通知"), QStringLiteral("sectionTitle"), card));

    const AppSettings current = m_store->settings();

    m_confirmSwitch = new ToggleSwitch(card);
    m_confirmSwitch->setObjectName(QStringLiteral("confirmSwitch"));
    m_confirmSwitch->setAccessibleName(tr("切换前确认"));
    m_confirmSwitch->setAccessibleDescription(
        tr("开启后，点击预设或恢复默认分辨率会先弹出确认框。"));
    m_confirmSwitch->setCheckedImmediately(current.confirmBeforeSwitch);
    cardLayout->addWidget(createSettingRow(
        tr("切换前确认"),
        tr("点击托盘预设或恢复默认分辨率后，先弹出确认框，再更改显示模式。"),
        m_confirmSwitch, card));

    auto *divider = new QFrame(card);
    divider->setObjectName(QStringLiteral("rowDivider"));
    divider->setFrameShape(QFrame::NoFrame);
    divider->setFixedHeight(1);
    cardLayout->addWidget(divider);

    m_notificationsSwitch = new ToggleSwitch(card);
    m_notificationsSwitch->setObjectName(QStringLiteral("notificationsSwitch"));
    m_notificationsSwitch->setAccessibleName(tr("显示系统通知"));
    m_notificationsSwitch->setAccessibleDescription(
        tr("开启后，切换成功、模式不受支持或切换失败时发送系统托盘气泡。"));
    m_notificationsSwitch->setCheckedImmediately(current.showNotifications);
    cardLayout->addWidget(createSettingRow(
        tr("显示系统通知"),
        tr("切换成功、该显示模式不受支持或切换失败时，通过系统托盘气泡提示结果。"),
        m_notificationsSwitch, card));
    rootLayout->addWidget(card);

    auto *hintLabel = makeLabel(
        tr("关闭“切换前确认”后，点击预设或恢复默认分辨率会立即生效，请谨慎操作；仍可随时在本窗口重新开启。"),
        QStringLiteral("settingsHint"), this);
    hintLabel->setWordWrap(true);
    rootLayout->addWidget(hintLabel);

    // ---- 底部操作区 ----
    auto *footerLayout = new QHBoxLayout;
    footerLayout->setSpacing(8);
    auto *storageHint = makeLabel(tr("设置保存在同目录的 qres-presets.json，重启后继续生效。"),
                                  QStringLiteral("helperText"), this);
    storageHint->setWordWrap(true);
    footerLayout->addWidget(storageHint, 1);

    auto *cancelButton = new QPushButton(tr("取消"), this);
    cancelButton->setObjectName(QStringLiteral("cancelSettingsButton"));
    cancelButton->setAutoDefault(false);
    Theme::setButtonKind(cancelButton, "secondary");
    auto *saveButton = new QPushButton(tr("保存设置"), this);
    saveButton->setObjectName(QStringLiteral("saveSettingsButton"));
    saveButton->setDefault(true);
    Theme::setButtonKind(saveButton, "primary");
    connect(cancelButton, &QPushButton::clicked, this, &SettingsDialog::reject);
    connect(saveButton, &QPushButton::clicked, this, &SettingsDialog::accept);
    footerLayout->addWidget(cancelButton);
    footerLayout->addWidget(saveButton);
    rootLayout->addLayout(footerLayout);

    adjustSize();
    Theme::polishWindow(this);
}

void SettingsDialog::accept()
{
    AppSettings updated = m_store->settings();
    updated.confirmBeforeSwitch = m_confirmSwitch->isChecked();
    updated.showNotifications = m_notificationsSwitch->isChecked();

    QString error;
    if (!m_store->updateSettings(updated, &error)) {
        QMessageBox box(QMessageBox::Warning, tr("无法保存设置"),
                        tr("设置未能写入配置文件，已保留原来的开关。"),
                        QMessageBox::Ok, this);
        box.setTextFormat(Qt::PlainText);
        box.setInformativeText(error);
        if (QPushButton *okButton = qobject_cast<QPushButton *>(box.button(QMessageBox::Ok))) {
            okButton->setText(tr("确定"));
            Theme::setButtonKind(okButton, "primary");
        }
        Theme::prepareMessageBox(&box);
        box.exec();
        return;
    }
    QDialog::accept();
}
