#include "PresetEditDialog.h"

#include "../core/PresetStore.h"
#include "Theme.h"

#include <QComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStyle>
#include <QUuid>
#include <QVBoxLayout>

#include <utility>

namespace {

QLabel *makeLabel(const QString &text, const QString &objectName, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setObjectName(objectName);
    label->setTextFormat(Qt::PlainText);
    return label;
}

QLabel *makeFieldLabel(const QString &text, QWidget *parent)
{
    auto *label = makeLabel(text, QStringLiteral("fieldLabel"), parent);
    label->setMinimumWidth(78);
    return label;
}

QVBoxLayout *makeNumberField(const QString &labelText, QSpinBox *spin, QWidget *parent)
{
    auto *column = new QVBoxLayout;
    column->setSpacing(6);
    auto *label = makeLabel(labelText, QStringLiteral("fieldLabel"), parent);
    label->setMinimumWidth(0);
    column->addWidget(label);
    column->addWidget(spin);
    return column;
}

// 更改动态属性后需要重新 polish，Qt 样式表才会应用新的状态颜色。
void setSupportState(QLabel *label, const char *state)
{
    label->setProperty("state", QString::fromLatin1(state));
    if (QStyle *style = label->style()) {
        style->unpolish(label);
        style->polish(label);
    }
    label->update();
}

} // namespace

PresetEditDialog::PresetEditDialog(PresetStore *store, DisplayManager *displayManager,
                                   const Preset *existing, QWidget *parent)
    : QDialog(parent)
    , m_store(store)
    , m_displayManager(displayManager)
    , m_editing(existing ? std::optional<Preset>(*existing) : std::nullopt)
{
    setModal(true);
    setObjectName(QStringLiteral("presetEditDialog"));
    setWindowTitle(m_editing ? tr("编辑预设") : tr("添加预设"));
    setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
    setMinimumWidth(600);

    auto *rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(24, 22, 24, 20);
    rootLayout->setSpacing(14);

    // ---- 头部：应用图标 + 标题 + 一句说明，形成清晰层级 ----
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
    auto *titleLabel = makeLabel(windowTitle(), QStringLiteral("dialogTitle"), this);
    auto *subtitleLabel = makeLabel(
        m_editing ? tr("调整目标显示器与显示模式，保存后立即更新托盘菜单。")
                  : tr("为常用显示模式起个名字，保存后可从托盘菜单一键切换。"),
        QStringLiteral("dialogSubtitle"), this);
    subtitleLabel->setWordWrap(true);
    titleLayout->addWidget(titleLabel);
    titleLayout->addWidget(subtitleLabel);
    titleLayout->addStretch(1);
    headerLayout->addLayout(titleLayout, 1);
    rootLayout->addLayout(headerLayout);

    // ---- 基本信息卡片 ----
    auto *basicCard = new QFrame(this);
    basicCard->setObjectName(QStringLiteral("card"));
    auto *basicLayout = new QVBoxLayout(basicCard);
    basicLayout->setContentsMargins(20, 16, 20, 18);
    basicLayout->setSpacing(12);
    basicLayout->addWidget(makeLabel(tr("基本信息"), QStringLiteral("sectionTitle"), basicCard));

    auto *basicForm = new QFormLayout;
    basicForm->setContentsMargins(0, 0, 0, 0);
    basicForm->setHorizontalSpacing(16);
    basicForm->setVerticalSpacing(12);
    basicForm->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    basicForm->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    m_nameEdit = new QLineEdit(basicCard);
    m_nameEdit->setObjectName(QStringLiteral("presetNameEdit"));
    m_nameEdit->setAccessibleName(tr("预设名称"));
    m_nameEdit->setMaxLength(PresetLimits::MaxNameLength);
    m_nameEdit->setPlaceholderText(tr("例如：游戏 144 Hz"));
    m_nameEdit->setClearButtonEnabled(true);
    basicForm->addRow(makeFieldLabel(tr("预设名称"), basicCard), m_nameEdit);

    m_displayCombo = new QComboBox(basicCard);
    m_displayCombo->setObjectName(QStringLiteral("displayCombo"));
    m_displayCombo->setAccessibleName(tr("目标显示器"));
    m_displayCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_displayCombo->setMinimumContentsLength(28);
    basicForm->addRow(makeFieldLabel(tr("目标显示器"), basicCard), m_displayCombo);
    basicLayout->addLayout(basicForm);

    m_noticeLabel = new QLabel(basicCard);
    m_noticeLabel->setObjectName(QStringLiteral("missingDisplayNotice"));
    m_noticeLabel->setWordWrap(true);
    m_noticeLabel->setTextFormat(Qt::PlainText);
    m_noticeLabel->hide();
    basicLayout->addWidget(m_noticeLabel);
    rootLayout->addWidget(basicCard);

    // ---- 显示模式卡片：支持模式下拉框 + 三个并列的数值输入 ----
    auto *modeCard = new QFrame(this);
    modeCard->setObjectName(QStringLiteral("card"));
    auto *modeLayout = new QVBoxLayout(modeCard);
    modeLayout->setContentsMargins(20, 16, 20, 18);
    modeLayout->setSpacing(10);
    modeLayout->addWidget(makeLabel(tr("显示模式"), QStringLiteral("sectionTitle"), modeCard));
    auto *modeHint = makeLabel(tr("先从显示器支持的模式中挑选，或在下方手动输入宽、高和刷新率。"),
                               QStringLiteral("helperText"), modeCard);
    modeHint->setWordWrap(true);
    modeLayout->addWidget(modeHint);

    m_modeCombo = new QComboBox(modeCard);
    m_modeCombo->setObjectName(QStringLiteral("modeCombo"));
    m_modeCombo->setAccessibleName(tr("显示器支持的模式"));
    m_modeCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_modeCombo->setMinimumContentsLength(24);
    m_modeCombo->setMaxVisibleItems(18);
    modeLayout->addWidget(m_modeCombo);

    m_widthSpin = new QSpinBox(modeCard);
    m_widthSpin->setObjectName(QStringLiteral("widthSpin"));
    m_widthSpin->setAccessibleName(tr("分辨率宽度"));
    m_widthSpin->setRange(PresetLimits::MinWidth, PresetLimits::MaxWidth);
    m_widthSpin->setSuffix(QStringLiteral(" px"));
    m_widthSpin->setKeyboardTracking(false);

    m_heightSpin = new QSpinBox(modeCard);
    m_heightSpin->setObjectName(QStringLiteral("heightSpin"));
    m_heightSpin->setAccessibleName(tr("分辨率高度"));
    m_heightSpin->setRange(PresetLimits::MinHeight, PresetLimits::MaxHeight);
    m_heightSpin->setSuffix(QStringLiteral(" px"));
    m_heightSpin->setKeyboardTracking(false);

    m_refreshSpin = new QSpinBox(modeCard);
    m_refreshSpin->setObjectName(QStringLiteral("refreshSpin"));
    m_refreshSpin->setAccessibleName(tr("刷新率"));
    m_refreshSpin->setRange(PresetLimits::MinRefreshRate, PresetLimits::MaxRefreshRate);
    m_refreshSpin->setSuffix(QStringLiteral(" Hz"));
    m_refreshSpin->setKeyboardTracking(false);

    auto *numberRow = new QHBoxLayout;
    numberRow->setSpacing(12);
    numberRow->addLayout(makeNumberField(tr("宽度"), m_widthSpin, modeCard), 1);
    numberRow->addLayout(makeNumberField(tr("高度"), m_heightSpin, modeCard), 1);
    numberRow->addLayout(makeNumberField(tr("刷新率"), m_refreshSpin, modeCard), 1);
    modeLayout->addLayout(numberRow);

    m_supportLabel = new QLabel(modeCard);
    m_supportLabel->setObjectName(QStringLiteral("supportLabel"));
    m_supportLabel->setWordWrap(true);
    m_supportLabel->setTextFormat(Qt::PlainText);
    modeLayout->addWidget(m_supportLabel);
    rootLayout->addWidget(modeCard);

    // ---- 底部操作区：左侧提示，右侧“取消 / 保存”主次按钮 ----
    auto *footerLayout = new QHBoxLayout;
    footerLayout->setSpacing(8);
    auto *depthHint = makeLabel(tr("切换时沿用该显示器当前的色深"), QStringLiteral("helperText"), this);
    depthHint->setWordWrap(true);
    footerLayout->addWidget(depthHint, 1);
    auto *cancelButton = new QPushButton(tr("取消"), this);
    cancelButton->setObjectName(QStringLiteral("cancelPresetButton"));
    cancelButton->setAutoDefault(false);
    Theme::setButtonKind(cancelButton, "secondary");
    auto *saveButton = new QPushButton(m_editing ? tr("保存修改") : tr("保存预设"), this);
    saveButton->setObjectName(QStringLiteral("savePresetButton"));
    saveButton->setDefault(true);
    Theme::setButtonKind(saveButton, "primary");
    connect(cancelButton, &QPushButton::clicked, this, &PresetEditDialog::reject);
    connect(saveButton, &QPushButton::clicked, this, &PresetEditDialog::accept);
    footerLayout->addWidget(cancelButton);
    footerLayout->addWidget(saveButton);
    rootLayout->addLayout(footerLayout);

    // 先填入显示器列表和初始值，再连接“用户操作”信号，避免初始化时重置字段。
    populateDisplays();
    const DisplayInfo *display = selectedDisplay();
    int width = display ? display->width : PresetLimits::MinWidth;
    int height = display ? display->height : PresetLimits::MinHeight;
    int refreshRate = display ? display->refreshRate : PresetLimits::MinRefreshRate;

    if (m_editing && !m_originalTargetMissing) {
        // 原预设的目标显示器仍在：回填原预设，不强制改回当前模式。
        width = m_editing->width;
        height = m_editing->height;
        refreshRate = m_editing->refreshRate;
    }
    if (m_editing)
        m_nameEdit->setText(m_editing->name);
    else
        m_nameEdit->setText(m_store ? m_store->suggestPresetName() : tr("新预设"));

    m_availableModes = display ? m_displayManager->availableModes(display->deviceName) : QList<DisplayMode>();
    populateModes(width, height, refreshRate);
    setModeFields(width, height, refreshRate);

    connect(m_displayCombo, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, &PresetEditDialog::onDisplayChanged);
    connect(m_modeCombo, QOverload<int>::of(&QComboBox::activated),
            this, &PresetEditDialog::onModeActivated);
    connect(m_widthSpin, QOverload<int>::of(&QSpinBox::valueChanged),
            this, &PresetEditDialog::onModeFieldChanged);
    connect(m_heightSpin, QOverload<int>::of(&QSpinBox::valueChanged),
            this, &PresetEditDialog::onModeFieldChanged);
    connect(m_refreshSpin, QOverload<int>::of(&QSpinBox::valueChanged),
            this, &PresetEditDialog::onModeFieldChanged);

    adjustSize();
    Theme::polishWindow(this);
    m_nameEdit->setFocus();
    m_nameEdit->selectAll();
}

void PresetEditDialog::populateDisplays()
{
    const QSignalBlocker blocker(m_displayCombo);
    m_displayCombo->clear();

    int preferredRow = -1;
    int primaryRow = 0;
    const QList<DisplayInfo> &displays = m_displayManager->displays();
    for (int row = 0; row < displays.size(); ++row) {
        const DisplayInfo &display = displays.at(row);
        m_displayCombo->addItem(QStringLiteral("%1 · %2").arg(display.label(), display.modeText()),
                                display.deviceName);
        m_displayCombo->setItemData(
            row,
            tr("适配器：%1\n显示器：%2\n设备名：%3")
                .arg(display.adapterName, display.monitorName, display.deviceName),
            Qt::ToolTipRole);
        if (display.primary)
            primaryRow = row;
    }

    QString missingDetail;
    if (m_editing) {
        if (!m_editing->deviceName.isEmpty()) {
            for (int row = 0; row < displays.size(); ++row) {
                if (displays.at(row).deviceName.compare(m_editing->deviceName, Qt::CaseInsensitive) == 0) {
                    preferredRow = row;
                    break;
                }
            }
            if (preferredRow < 0)
                missingDetail = m_editing->deviceName;
        } else if (m_editing->displayIndex >= 0 && m_editing->displayIndex < displays.size()) {
            preferredRow = m_editing->displayIndex;
        } else {
            missingDetail = tr("序号 %1").arg(m_editing->displayIndex + 1);
        }
    }

    m_originalTargetMissing = m_editing && preferredRow < 0;
    m_displayCombo->setCurrentIndex(m_originalTargetMissing
                                        ? primaryRow
                                        : (preferredRow >= 0 ? preferredRow : primaryRow));
    if (m_originalTargetMissing) {
        m_noticeLabel->setText(
            tr("原预设的目标显示器（%1）当前未连接，已先选中列表中的其他显示器；保存后将改为控制新选择的显示器。")
                .arg(missingDetail));
        m_noticeLabel->show();
    }
}

const DisplayInfo *PresetEditDialog::selectedDisplay() const
{
    const QString deviceName = m_displayCombo->currentData().toString();
    if (deviceName.isEmpty())
        return nullptr;
    return m_displayManager->resolveTarget(deviceName, -1);
}

void PresetEditDialog::populateModes(int width, int height, int refreshRate)
{
    const QSignalBlocker blocker(m_modeCombo);
    m_modeCombo->clear();
    m_modeCombo->addItem(tr("从支持的模式中选择（可选）"));

    int matchingIndex = 0;
    for (const DisplayMode &mode : std::as_const(m_availableModes)) {
        m_modeCombo->addItem(formatDisplayMode(mode.width, mode.height, mode.refreshRate),
                             QVariantList{mode.width, mode.height, mode.refreshRate});
        if (mode.width == width && mode.height == height && mode.refreshRate == refreshRate
            && matchingIndex == 0) {
            matchingIndex = m_modeCombo->count() - 1;
        }
    }
    m_modeCombo->setCurrentIndex(matchingIndex);
}

void PresetEditDialog::setModeFields(int width, int height, int refreshRate)
{
    {
        const QSignalBlocker widthBlocker(m_widthSpin);
        const QSignalBlocker heightBlocker(m_heightSpin);
        const QSignalBlocker refreshBlocker(m_refreshSpin);
        m_widthSpin->setValue(width);
        m_heightSpin->setValue(height);
        m_refreshSpin->setValue(refreshRate);
    }
    syncModeComboToFields();
    updateSupportStatus();
}

void PresetEditDialog::syncModeComboToFields()
{
    const int width = m_widthSpin->value();
    const int height = m_heightSpin->value();
    const int refreshRate = m_refreshSpin->value();
    int matchingIndex = 0;
    for (int index = 1; index < m_modeCombo->count(); ++index) {
        const QVariantList values = m_modeCombo->itemData(index).toList();
        if (values.size() == 3 && values.at(0).toInt() == width && values.at(1).toInt() == height
            && values.at(2).toInt() == refreshRate) {
            matchingIndex = index;
            break;
        }
    }
    const QSignalBlocker blocker(m_modeCombo);
    m_modeCombo->setCurrentIndex(matchingIndex);
}

void PresetEditDialog::onDisplayChanged(int comboIndex)
{
    Q_UNUSED(comboIndex)
    if (m_noticeLabel)
        m_noticeLabel->hide();

    const DisplayInfo *display = selectedDisplay();
    if (!display) {
        m_availableModes.clear();
        populateModes(PresetLimits::MinWidth, PresetLimits::MinHeight, PresetLimits::MinRefreshRate);
        updateSupportStatus();
        return;
    }

    // 改选显示器后从该显示器当前模式开始，避免带着上一台显示器的目标值。
    m_availableModes = m_displayManager->availableModes(display->deviceName);
    populateModes(display->width, display->height, display->refreshRate);
    setModeFields(display->width, display->height, display->refreshRate);
}

void PresetEditDialog::onModeActivated(int comboIndex)
{
    if (comboIndex <= 0)
        return;
    const QVariantList values = m_modeCombo->itemData(comboIndex).toList();
    if (values.size() != 3)
        return;
    setModeFields(values.at(0).toInt(), values.at(1).toInt(), values.at(2).toInt());
}

void PresetEditDialog::onModeFieldChanged()
{
    syncModeComboToFields();
    updateSupportStatus();
}

void PresetEditDialog::updateSupportStatus()
{
    const DisplayInfo *display = selectedDisplay();
    if (!display) {
        setSupportState(m_supportLabel, "warn");
        m_supportLabel->setText(tr("当前没有可用的目标显示器，请检查显示器连接。"));
        return;
    }

    const int width = m_widthSpin->value();
    const int height = m_heightSpin->value();
    const int refreshRate = m_refreshSpin->value();
    if (width == display->width && height == display->height
        && refreshRate == display->refreshRate) {
        setSupportState(m_supportLabel, "ok");
        m_supportLabel->setText(tr("✓ 当前就是该显示器的模式，切换时将无需更改。"));
        return;
    }

    bool supported = false;
    for (const DisplayMode &mode : std::as_const(m_availableModes)) {
        if (mode.width == width && mode.height == height && mode.refreshRate == refreshRate) {
            supported = true;
            break;
        }
    }
    if (supported) {
        setSupportState(m_supportLabel, "ok");
        m_supportLabel->setText(
            tr("✓ 当前显示器报告支持此模式（色深 %1 位，共枚举到 %2 个模式）。")
                .arg(display->bitsPerPixel)
                .arg(m_availableModes.size()));
    } else {
        setSupportState(m_supportLabel, "warn");
        m_supportLabel->setText(
            tr("⚠ 当前显示器未报告支持此模式（色深 %1 位）。仍可保存，但切换时可能提示“该显示模式不受支持”。")
                .arg(display->bitsPerPixel));
    }
}

void PresetEditDialog::showInputWarning(const QString &text)
{
    QMessageBox box(QMessageBox::Warning, windowTitle(), text, QMessageBox::Ok, this);
    if (QPushButton *okButton = qobject_cast<QPushButton *>(box.button(QMessageBox::Ok))) {
        okButton->setText(tr("确定"));
        Theme::setButtonKind(okButton, "primary");
    }
    Theme::prepareMessageBox(&box);
    box.exec();
}

void PresetEditDialog::accept()
{
    const QString name = m_nameEdit->text().trimmed();
    if (name.isEmpty()) {
        showInputWarning(tr("请输入预设名称。"));
        m_nameEdit->setFocus();
        return;
    }

    const DisplayInfo *display = selectedDisplay();
    if (!display) {
        showInputWarning(tr("目标显示器当前不可用，请重新选择显示器。"));
        return;
    }

    Preset result = m_editing ? *m_editing : Preset{};
    if (!m_editing)
        result.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    result.name = name;
    result.displayIndex = display->index;
    result.deviceName = display->deviceName;
    result.width = m_widthSpin->value();
    result.height = m_heightSpin->value();
    result.refreshRate = m_refreshSpin->value();

    if (!result.isValid()) {
        showInputWarning(tr("预设字段无效，请检查名称、显示器序号、分辨率和刷新率。"));
        return;
    }

    m_result = result;
    QDialog::accept();
}
