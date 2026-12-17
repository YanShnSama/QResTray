#include "PresetManagerDialog.h"

#include "../core/DisplayManager.h"
#include "../core/PresetStore.h"
#include "PresetEditDialog.h"
#include "Theme.h"

#include <QAbstractItemView>
#include <QBrush>
#include <QColor>
#include <QFont>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace {

constexpr int KindRole = Qt::UserRole + 1;

QTableWidgetItem *makeItem(const QString &text, Qt::Alignment alignment = Qt::AlignLeft | Qt::AlignVCenter)
{
    auto *item = new QTableWidgetItem(text);
    item->setTextAlignment(static_cast<int>(alignment));
    return item;
}

} // namespace

PresetManagerDialog::PresetManagerDialog(PresetStore *store, DisplayManager *displayManager,
                                         QWidget *parent)
    : QDialog(parent)
    , m_store(store)
    , m_displayManager(displayManager)
{
    setModal(true);
    setObjectName(QStringLiteral("presetManagerDialog"));
    setWindowTitle(tr("管理预设"));
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    setMinimumSize(820, 460);
    resize(900, 540);

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(24, 22, 24, 20);
    rootLayout->setSpacing(14);

    // ---- 头部：应用图标 + 标题 + 说明，右侧显示数量胶囊 ----
    auto *headerLayout = new QHBoxLayout;
    headerLayout->setSpacing(14);
    auto *iconLabel = new QLabel(this);
    iconLabel->setObjectName(QStringLiteral("brandIcon"));
    iconLabel->setFixedSize(52, 52);
    iconLabel->setAlignment(Qt::AlignCenter);
    iconLabel->setPixmap(Theme::appPixmap(48));
    headerLayout->addWidget(iconLabel, 0, Qt::AlignTop);

    auto *titleLayout = new QVBoxLayout;
    titleLayout->setSpacing(3);
    auto *titleLabel = new QLabel(tr("预设管理"), this);
    titleLabel->setObjectName(QStringLiteral("dialogTitle"));
    titleLabel->setTextFormat(Qt::PlainText);
    auto *subtitleLabel = new QLabel(
        tr("为每台显示器保存常用显示模式，点击托盘菜单即可切换。双击个人预设可以编辑。"), this);
    subtitleLabel->setObjectName(QStringLiteral("dialogSubtitle"));
    subtitleLabel->setTextFormat(Qt::PlainText);
    subtitleLabel->setWordWrap(true);
    titleLayout->addWidget(titleLabel);
    titleLayout->addWidget(subtitleLabel);
    titleLayout->addStretch(1);
    headerLayout->addLayout(titleLayout, 1);

    m_summaryLabel = new QLabel(this);
    m_summaryLabel->setObjectName(QStringLiteral("summaryBadge"));
    m_summaryLabel->setTextFormat(Qt::PlainText);
    headerLayout->addWidget(m_summaryLabel, 0, Qt::AlignTop);
    rootLayout->addLayout(headerLayout);

    m_emptyHint = new QLabel(
        tr("还没有个人预设。点击左下角“添加预设”，为常用显示模式创建第一条快捷入口。"), this);
    m_emptyHint->setObjectName(QStringLiteral("emptyHint"));
    m_emptyHint->setTextFormat(Qt::PlainText);
    m_emptyHint->setWordWrap(true);
    rootLayout->addWidget(m_emptyHint);

    m_table = new QTableWidget(this);
    m_table->setObjectName(QStringLiteral("presetsTable"));
    m_table->setAccessibleName(tr("预设列表"));
    m_table->setColumnCount(5);
    m_table->setHorizontalHeaderLabels({tr("名称"), tr("显示器"), tr("分辨率"), tr("刷新率"), tr("类型")});
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setAlternatingRowColors(true);
    m_table->setShowGrid(false);
    m_table->setWordWrap(false);
    m_table->setTextElideMode(Qt::ElideMiddle);
    m_table->setMouseTracking(true);
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setDefaultSectionSize(46);
    m_table->horizontalHeader()->setHighlightSections(false);
    m_table->horizontalHeader()->setMinimumHeight(42);
    m_table->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_table->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(4, QHeaderView::ResizeToContents);
    m_table->setMinimumHeight(290);
    rootLayout->addWidget(m_table, 1);

    auto *buttonLayout = new QHBoxLayout;
    buttonLayout->setSpacing(8);
    m_addButton = new QPushButton(tr("添加预设…"), this);
    m_addButton->setObjectName(QStringLiteral("addPresetButton"));
    Theme::setButtonKind(m_addButton, "primary");
    m_editButton = new QPushButton(tr("编辑…"), this);
    m_editButton->setObjectName(QStringLiteral("editPresetButton"));
    Theme::setButtonKind(m_editButton, "secondary");
    m_deleteButton = new QPushButton(tr("删除"), this);
    m_deleteButton->setObjectName(QStringLiteral("deletePresetButton"));
    Theme::setButtonKind(m_deleteButton, "danger");
    auto *closeButton = new QPushButton(tr("关闭"), this);
    closeButton->setObjectName(QStringLiteral("closeManagerButton"));
    Theme::setButtonKind(closeButton, "secondary");
    closeButton->setAutoDefault(false);
    m_addButton->setAutoDefault(false);
    m_editButton->setAutoDefault(false);
    m_deleteButton->setAutoDefault(false);
    buttonLayout->addWidget(m_addButton);
    buttonLayout->addWidget(m_editButton);
    buttonLayout->addWidget(m_deleteButton);
    buttonLayout->addStretch(1);
    buttonLayout->addWidget(closeButton);
    rootLayout->addLayout(buttonLayout);

    connect(m_addButton, &QPushButton::clicked, this, &PresetManagerDialog::addPreset);
    connect(m_editButton, &QPushButton::clicked, this, &PresetManagerDialog::editSelected);
    connect(m_deleteButton, &QPushButton::clicked, this, &PresetManagerDialog::deleteSelected);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_table, &QTableWidget::itemSelectionChanged, this, &PresetManagerDialog::updateButtons);
    connect(m_table, &QTableWidget::itemDoubleClicked, this,
            [this](QTableWidgetItem *) { editSelected(); });
    connect(m_store, &PresetStore::changed, this, &PresetManagerDialog::reloadTable);

    reloadTable();
    Theme::polishWindow(this);
}

QString PresetManagerDialog::displayLabelForPreset(const Preset &preset) const
{
    const DisplayInfo *display = m_displayManager->resolveTarget(preset.deviceName, preset.displayIndex);
    if (display)
        return display->label();
    const QString ordinal = tr("显示器 %1").arg(preset.displayIndex + 1);
    return preset.deviceName.isEmpty() ? tr("%1（未找到）").arg(ordinal)
                                       : tr("%1（未连接）").arg(ordinal);
}

void PresetManagerDialog::reloadTable()
{
    const RowSelection previous = selectedRow();
    m_table->setRowCount(0);
    m_summaryLabel->setText(tr("%1 条预设 · %2 台显示器")
                                .arg(m_store->presets().size())
                                .arg(m_displayManager->displays().size()));
    m_emptyHint->setVisible(m_store->presets().isEmpty());

    const QBrush builtInBrush(QColor(122, 122, 122));
    QFont builtInFont = m_table->font();
    builtInFont.setItalic(true);

    auto addRow = [this, &builtInBrush, &builtInFont](int row, const QString &name,
                                                      const QString &display, const QString &resolution,
                                                      const QString &refresh, const QString &kindText,
                                                      const QString &kind, const QString &key,
                                                      const QString &tooltip, bool builtIn) {
        QTableWidgetItem *nameItem = makeItem(name);
        nameItem->setData(KindRole, kind);
        nameItem->setData(Qt::UserRole, key);
        nameItem->setToolTip(tooltip);
        m_table->setItem(row, 0, nameItem);
        m_table->setItem(row, 1, makeItem(display));
        m_table->setItem(row, 2, makeItem(resolution, Qt::AlignCenter));
        m_table->setItem(row, 3, makeItem(refresh, Qt::AlignCenter));
        m_table->setItem(row, 4, makeItem(kindText));
        if (builtIn) {
            for (int column = 0; column < 5; ++column) {
                QTableWidgetItem *item = m_table->item(row, column);
                item->setFont(builtInFont);
                item->setForeground(builtInBrush);
            }
        }
    };

    int row = 0;
    for (const Preset &preset : m_store->presets()) {
        m_table->insertRow(row);
        const QString deviceTip = preset.deviceName.isEmpty()
            ? tr("按屏幕序号 %1 查找（未保存设备名）").arg(preset.displayIndex + 1)
            : tr("设备名：%1").arg(preset.deviceName);
        addRow(row, preset.name, displayLabelForPreset(preset),
               QStringLiteral("%1 × %2").arg(preset.width).arg(preset.height),
               QStringLiteral("%1 Hz").arg(preset.refreshRate), tr("我的预设"),
               QStringLiteral("preset"), preset.id,
               tr("双击可编辑。\n%1").arg(deviceTip), false);
        ++row;
    }

    for (const RestorePoint &point : m_store->restorePoints()) {
        m_table->insertRow(row);
        const DisplayInfo *display = m_displayManager->resolveTarget(point.deviceName, -1);
        const QString displayLabel = display
            ? display->label()
            : tr("显示器 %1（未连接）").arg(point.displayIndex + 1);
        addRow(row, tr("恢复默认分辨率"), displayLabel,
               QStringLiteral("%1 × %2").arg(point.width).arg(point.height),
               QStringLiteral("%1 Hz").arg(point.refreshRate), tr("恢复点 · 内置"),
               QStringLiteral("restore"), point.deviceName,
               tr("首次识别该显示器时的模式（设备名：%1）。\n可在托盘菜单“恢复默认分辨率”中使用。")
                   .arg(point.deviceName),
               true);
        ++row;
    }

    // 尽量保持原来的选择；原行已不存在时选择第一行。
    bool restored = false;
    if (previous.isValid()) {
        for (int candidate = 0; candidate < m_table->rowCount(); ++candidate) {
            const QTableWidgetItem *item = m_table->item(candidate, 0);
            if (item && item->data(KindRole).toString() == previous.kind
                && item->data(Qt::UserRole).toString() == previous.key) {
                m_table->selectRow(candidate);
                restored = true;
                break;
            }
        }
    }
    if (!restored && m_table->rowCount() > 0)
        m_table->selectRow(0);
    updateButtons();
}

PresetManagerDialog::RowSelection PresetManagerDialog::selectedRow() const
{
    const int row = m_table->currentRow();
    const QTableWidgetItem *item = row >= 0 ? m_table->item(row, 0) : nullptr;
    if (!item)
        return {};
    RowSelection selection;
    selection.kind = item->data(KindRole).toString();
    selection.key = item->data(Qt::UserRole).toString();
    return selection;
}

void PresetManagerDialog::updateButtons()
{
    const RowSelection selection = selectedRow();
    m_editButton->setEnabled(selection.isValid() && selection.isUserPreset());
    m_deleteButton->setEnabled(selection.isValid() && selection.isUserPreset());
}

void PresetManagerDialog::selectUserPreset(const QString &id)
{
    for (int row = 0; row < m_table->rowCount(); ++row) {
        const QTableWidgetItem *item = m_table->item(row, 0);
        if (item && item->data(KindRole).toString() == QStringLiteral("preset")
            && item->data(Qt::UserRole).toString() == id) {
            m_table->selectRow(row);
            m_table->scrollToItem(item, QAbstractItemView::PositionAtCenter);
            return;
        }
    }
}

void PresetManagerDialog::showStorageError(const QString &title, const QString &detail)
{
    QMessageBox box(QMessageBox::Critical, title, detail, QMessageBox::Ok, this);
    box.setTextFormat(Qt::PlainText);
    if (QPushButton *okButton = qobject_cast<QPushButton *>(box.button(QMessageBox::Ok))) {
        okButton->setText(tr("确定"));
        Theme::setButtonKind(okButton, "primary");
    }
    Theme::prepareMessageBox(&box);
    box.exec();
}

void PresetManagerDialog::addPreset()
{
    PresetEditDialog dialog(m_store, m_displayManager, nullptr, this);
    if (dialog.exec() != QDialog::Accepted)
        return;

    const Preset preset = dialog.preset();
    QString error;
    if (!m_store->addPreset(preset, &error)) {
        showStorageError(tr("无法保存预设"), error);
        return;
    }
    selectUserPreset(preset.id);
}

void PresetManagerDialog::editSelected()
{
    const RowSelection selection = selectedRow();
    if (!selection.isValid() || !selection.isUserPreset())
        return;

    const std::optional<Preset> existing = m_store->presetById(selection.key);
    if (!existing) {
        reloadTable();
        return;
    }

    PresetEditDialog dialog(m_store, m_displayManager, &existing.value(), this);
    if (dialog.exec() != QDialog::Accepted)
        return;

    const Preset updated = dialog.preset();
    QString error;
    if (!m_store->updatePreset(updated, &error)) {
        showStorageError(tr("无法保存预设修改"), error);
        return;
    }
    selectUserPreset(updated.id);
}

void PresetManagerDialog::deleteSelected()
{
    const RowSelection selection = selectedRow();
    if (!selection.isValid() || !selection.isUserPreset())
        return;
    const std::optional<Preset> existing = m_store->presetById(selection.key);
    if (!existing) {
        reloadTable();
        return;
    }

    QMessageBox box(QMessageBox::Warning, tr("删除预设"),
                    tr("确定删除预设“%1”吗？").arg(existing->name), QMessageBox::NoButton, this);
    box.setTextFormat(Qt::PlainText);
    box.setInformativeText(tr("只会删除这条预设，不会更改当前显示模式。"));
    QPushButton *deleteButton = box.addButton(tr("删除"), QMessageBox::DestructiveRole);
    QPushButton *cancelButton = box.addButton(tr("取消"), QMessageBox::RejectRole);
    Theme::setButtonKind(deleteButton, "danger");
    Theme::setButtonKind(cancelButton, "secondary");
    box.setDefaultButton(cancelButton);
    Theme::prepareMessageBox(&box);
    box.exec();
    if (box.clickedButton() != deleteButton)
        return;

    QString error;
    if (!m_store->removePreset(selection.key, &error))
        showStorageError(tr("无法删除预设"), error);
}
