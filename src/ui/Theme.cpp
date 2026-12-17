#include "Theme.h"

#include <QApplication>
#include <QColor>
#include <QFont>
#include <QFontDatabase>
#include <QIcon>
#include <QLabel>
#include <QMessageBox>
#include <QPalette>
#include <QPushButton>
#include <QStringList>
#include <QStyle>
#include <QStyleFactory>
#include <QWidget>

#ifdef Q_OS_WIN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>
#endif

namespace {

QStringList uiFontFamilies()
{
    // Windows 11 的 Segoe UI Variable 负责西文与数字，中文由微软雅黑 UI 补足。
    // 按优先级保留所有已安装的字体族，Qt 会在缺字时自动回退。
    QStringList families;
    const QStringList installed = QFontDatabase().families();
    for (const QString &candidate : {QStringLiteral("Segoe UI Variable Text"),
                                     QStringLiteral("Microsoft YaHei UI"),
                                     QStringLiteral("Segoe UI"),
                                     QStringLiteral("Microsoft YaHei")}) {
        if (installed.contains(candidate, Qt::CaseInsensitive) && !families.contains(candidate))
            families.append(candidate);
    }
    return families;
}

QString styleSheet()
{
    return QString::fromUtf8(R"QSS(
/* ============================================================
   Windows 11 Fluent 浅色主题
   画布：#F3F3F3  卡片：#FFFFFF  强调色：#0067C0
   ============================================================ */
QDialog#presetEditDialog,
QDialog#presetManagerDialog,
QDialog#settingsDialog {
    background-color: #F3F3F3;
}
QDialog#presetEditDialog QLabel,
QDialog#presetManagerDialog QLabel,
QDialog#settingsDialog QLabel {
    color: #1F1F1F;
    background-color: transparent;
}
QLabel#dialogTitle {
    color: #1A1A1A;
    font-size: 24px;
    font-weight: 600;
}
QLabel#dialogSubtitle {
    color: #616161;
    font-size: 13px;
}
QLabel#sectionTitle {
    color: #1F1F1F;
    font-size: 14px;
    font-weight: 600;
}
QLabel#fieldLabel {
    color: #4B4B4B;
    font-size: 12px;
    font-weight: 600;
}
QLabel#helperText {
    color: #737373;
    font-size: 12px;
}
QLabel#settingTitle {
    color: #1F1F1F;
    font-size: 14px;
    font-weight: 600;
}
QLabel#settingDescription {
    color: #6A6A6A;
    font-size: 12px;
}
QFrame#card {
    background-color: #FFFFFF;
    border: 1px solid #E3E3E3;
    border-radius: 8px;
}
QFrame#rowDivider {
    min-height: 1px;
    max-height: 1px;
    border: none;
    background-color: #EDEDED;
}

/* Fluent InfoBar / 状态提示：由动态属性 state 控制颜色 */
QLabel#supportLabel {
    border: 1px solid #E3E3E3;
    border-radius: 6px;
    padding: 10px 12px;
    background-color: #F7F7F7;
    color: #575757;
    font-size: 12px;
}
QLabel#supportLabel[state="ok"] {
    border: 1px solid #C3E7D3;
    background-color: #F1FAF5;
    color: #0B6A3C;
}
QLabel#supportLabel[state="warn"] {
    border: 1px solid #F1D6A4;
    background-color: #FFF8EC;
    color: #7A4E00;
}
QLabel#missingDisplayNotice {
    border: 1px solid #F1D6A4;
    border-radius: 6px;
    padding: 10px 12px;
    background-color: #FFF8EC;
    color: #7A4E00;
    font-size: 12px;
}
QLabel#summaryBadge {
    border: 1px solid #C8DDF0;
    border-radius: 14px;
    padding: 6px 12px;
    background-color: #EBF3FA;
    color: #005A9E;
    font-size: 12px;
    font-weight: 600;
}
QLabel#emptyHint {
    border: 1px solid #C8DDF0;
    border-radius: 6px;
    padding: 10px 12px;
    background-color: #F5F9FD;
    color: #3D5F7F;
    font-size: 12px;
}
QLabel#settingsHint {
    border: 1px solid #E0E0E0;
    border-radius: 6px;
    padding: 10px 12px;
    background-color: #FAFAFA;
    color: #5F5F5F;
    font-size: 12px;
}

/* ============================================================
   Fluent 输入控件：5px 圆角、浅底边、底部强调线聚焦
   ============================================================ */
QLineEdit,
QComboBox,
QSpinBox {
    min-height: 22px;
    padding: 8px 12px;
    color: #1F1F1F;
    background-color: #FFFFFF;
    border: 1px solid #D1D1D1;
    border-bottom: 1px solid #B8B8B8;
    border-radius: 5px;
    selection-background-color: #CCE4F7;
    selection-color: #1A1A1A;
}
QLineEdit:hover,
QComboBox:hover,
QSpinBox:hover {
    background-color: #FCFCFC;
    border-color: #B8B8B8;
    border-bottom-color: #9E9E9E;
}
QLineEdit:focus,
QComboBox:focus,
QSpinBox:focus {
    padding-bottom: 7px;
    background-color: #FFFFFF;
    border: 1px solid #0067C0;
    border-bottom: 2px solid #0067C0;
}
QLineEdit:disabled,
QComboBox:disabled,
QSpinBox:disabled {
    color: #9A9A9A;
    background-color: #F5F5F5;
    border-color: #E5E5E5;
}

QComboBox {
    padding-right: 36px;
}
QComboBox::drop-down {
    subcontrol-origin: padding;
    subcontrol-position: top right;
    width: 34px;
    border: none;
    background: transparent;
}
QComboBox::down-arrow {
    image: url(:/icons/chevron-down.png);
    width: 12px;
    height: 12px;
}
QComboBox QAbstractItemView {
    padding: 4px;
    color: #1F1F1F;
    background-color: #FFFFFF;
    border: 1px solid #D1D1D1;
    border-radius: 6px;
    outline: 0;
    selection-background-color: #EAF3FB;
    selection-color: #005A9E;
}
QComboBox QAbstractItemView::item {
    min-height: 30px;
    padding: 4px 8px;
    border-radius: 4px;
}

QSpinBox {
    padding-right: 36px;
}
QSpinBox::up-button {
    subcontrol-origin: border;
    subcontrol-position: top right;
    width: 28px;
    margin: 3px 3px 0px 0px;
    border: none;
    border-left: 1px solid #E5E5E5;
    border-top-right-radius: 4px;
    background: transparent;
}
QSpinBox::down-button {
    subcontrol-origin: border;
    subcontrol-position: bottom right;
    width: 28px;
    margin: 0px 3px 3px 0px;
    border: none;
    border-left: 1px solid #E5E5E5;
    border-bottom-right-radius: 4px;
    background: transparent;
}
QSpinBox::up-button:hover,
QSpinBox::down-button:hover {
    background-color: #F0F0F0;
}
QSpinBox::up-arrow {
    image: url(:/icons/chevron-up.png);
    width: 10px;
    height: 10px;
}
QSpinBox::down-arrow {
    image: url(:/icons/chevron-down.png);
    width: 10px;
    height: 10px;
}

/* ============================================================
   Fluent 按钮：5px 圆角、底边略深；主按钮使用 Win11 强调蓝
   ============================================================ */
QPushButton {
    min-height: 20px;
    padding: 8px 18px;
    color: #1F1F1F;
    background-color: #FFFFFF;
    border: 1px solid #D1D1D1;
    border-bottom: 1px solid #B8B8B8;
    border-radius: 5px;
    font-size: 13px;
    font-weight: 600;
}
QPushButton:hover {
    background-color: #F7F7F7;
    border-color: #C3C3C3;
    border-bottom-color: #A8A8A8;
}
QPushButton:pressed {
    color: #5A5A5A;
    background-color: #F0F0F0;
    border-bottom-color: #B8B8B8;
}
QPushButton:focus {
    border-color: #0067C0;
}
QPushButton:disabled {
    color: #A0A0A0;
    background-color: #F5F5F5;
    border-color: #E5E5E5;
}
QPushButton[kind="primary"] {
    color: #FFFFFF;
    background-color: #0067C0;
    border: 1px solid #0067C0;
    border-bottom: 1px solid #005A9E;
}
QPushButton[kind="primary"]:hover {
    background-color: #1975C5;
    border-color: #1975C5;
    border-bottom-color: #0067C0;
}
QPushButton[kind="primary"]:pressed {
    color: #F0F0F0;
    background-color: #005A9E;
    border-color: #005A9E;
}
QPushButton[kind="primary"]:focus {
    border-color: #4DA3E3;
}
QPushButton[kind="primary"]:disabled {
    color: #F5F5F5;
    background-color: #9CC4E4;
    border-color: #9CC4E4;
}
QPushButton[kind="danger"] {
    color: #C42B1C;
    background-color: #FFFFFF;
    border-color: #E0B8B3;
    border-bottom-color: #CB8981;
}
QPushButton[kind="danger"]:hover {
    background-color: #FDF3F2;
    border-color: #D9A29B;
    border-bottom-color: #C77C73;
}
QPushButton[kind="danger"]:pressed {
    background-color: #F9E9E7;
}
QPushButton[kind="danger"]:disabled {
    color: #D0AAA5;
    background-color: #FAF7F6;
    border-color: #EDE0DE;
}
QPushButton[kind="ghost"] {
    color: #005A9E;
    background-color: transparent;
    border-color: transparent;
}
QPushButton[kind="ghost"]:hover {
    background-color: #F0F0F0;
    border-color: #E5E5E5;
}

/* ============================================================
   Fluent 列表式表格
   ============================================================ */
QTableWidget#presetsTable {
    color: #1F1F1F;
    background-color: #FFFFFF;
    alternate-background-color: #FBFBFB;
    border: 1px solid #E3E3E3;
    border-radius: 8px;
    outline: 0;
    selection-background-color: #E5F1FB;
    selection-color: #1A1A1A;
}
QTableWidget#presetsTable QHeaderView {
    background-color: transparent;
    border: none;
}
QTableWidget#presetsTable QHeaderView::section {
    padding: 11px 12px;
    color: #5E5E5E;
    background-color: #FAFAFA;
    border: none;
    border-bottom: 1px solid #E5E5E5;
    font-size: 12px;
    font-weight: 600;
}
QTableWidget#presetsTable QHeaderView::section:first {
    border-top-left-radius: 7px;
    padding-left: 18px;
}
QTableWidget#presetsTable QHeaderView::section:last {
    border-top-right-radius: 7px;
    padding-right: 18px;
}
QTableWidget#presetsTable::item {
    padding: 0px 12px;
    border: none;
    border-bottom: 1px solid #F0F0F0;
}
QTableWidget#presetsTable::item:selected {
    color: #1A1A1A;
    background-color: #E5F1FB;
}
QTableWidget#presetsTable::item:hover:!selected {
    background-color: #F5F5F5;
}

QScrollBar:vertical {
    width: 10px;
    margin: 4px 2px;
    background: transparent;
}
QScrollBar::handle:vertical {
    min-height: 28px;
    border-radius: 3px;
    background: #CDCDCD;
}
QScrollBar::handle:vertical:hover {
    background: #A6A6A6;
}
QScrollBar::add-line:vertical,
QScrollBar::sub-line:vertical {
    height: 0px;
}
QScrollBar::add-page:vertical,
QScrollBar::sub-page:vertical {
    background: transparent;
}

/* ============================================================
   Win11 风格圆角托盘菜单 + Fluent 提示层
   ============================================================ */
QMenu {
    padding: 6px;
    color: #1F1F1F;
    background-color: #FAFAFA;
    border: 1px solid #D8D8D8;
    border-radius: 8px;
}
QMenu::item {
    margin: 1px 3px;
    padding: 7px 34px 7px 11px;
    border-radius: 5px;
    color: #1F1F1F;
    background-color: transparent;
    font-size: 13px;
}
QMenu::item:selected {
    color: #005A9E;
    background-color: #EAF3FB;
}
QMenu::item:disabled {
    color: #9E9E9E;
}
QMenu::separator {
    height: 1px;
    margin: 5px 10px;
    background-color: #E5E5E5;
}
QMenu::right-arrow {
    image: url(:/icons/chevron-right.png);
    width: 12px;
    height: 12px;
    margin-right: 8px;
}
QToolTip {
    padding: 6px 9px;
    color: #1F1F1F;
    background-color: #FFFFFF;
    border: 1px solid #D1D1D1;
    border-radius: 4px;
    font-size: 12px;
}
QMessageBox {
    background-color: #FFFFFF;
}
QMessageBox QLabel {
    color: #1F1F1F;
    background-color: transparent;
}
QMessageBox QLabel#qt_msgbox_label {
    min-width: 580px;
    color: #1A1A1A;
    font-size: 16px;
    font-weight: 600;
}
QMessageBox QLabel#qt_msgbox_informativelabel {
    color: #616161;
    font-size: 13px;
}
)QSS");
}

} // namespace

void Theme::apply(QApplication &app)
{
    if (QStyle *fusion = QStyleFactory::create(QStringLiteral("Fusion")))
        QApplication::setStyle(fusion);

    QFont uiFont = app.font();
    const QStringList families = uiFontFamilies();
    if (!families.isEmpty())
        uiFont.setFamilies(families);
    uiFont.setPointSizeF(10.0);
    app.setFont(uiFont);

    // 调色板供 Fusion 内置绘制逻辑（如 QMessageBox 图标、选区等）使用。
    QPalette palette = app.palette();
    palette.setColor(QPalette::Window, QColor(QStringLiteral("#F3F3F3")));
    palette.setColor(QPalette::WindowText, QColor(QStringLiteral("#1F1F1F")));
    palette.setColor(QPalette::Base, QColor(QStringLiteral("#FFFFFF")));
    palette.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#FBFBFB")));
    palette.setColor(QPalette::Text, QColor(QStringLiteral("#1F1F1F")));
    palette.setColor(QPalette::Button, QColor(QStringLiteral("#FFFFFF")));
    palette.setColor(QPalette::ButtonText, QColor(QStringLiteral("#1F1F1F")));
    palette.setColor(QPalette::Highlight, QColor(QStringLiteral("#0067C0")));
    palette.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#FFFFFF")));
    palette.setColor(QPalette::ToolTipBase, QColor(QStringLiteral("#FFFFFF")));
    palette.setColor(QPalette::ToolTipText, QColor(QStringLiteral("#1F1F1F")));
    palette.setColor(QPalette::PlaceholderText, QColor(QStringLiteral("#8A8A8A")));
    app.setPalette(palette);

    app.setStyleSheet(styleSheet());
}

QPixmap Theme::appPixmap(int logicalSize)
{
    const QIcon icon(QStringLiteral(":/icons/app.ico"));
    if (icon.isNull())
        return {};
    return icon.pixmap(QSize(logicalSize, logicalSize));
}

void Theme::setButtonKind(QPushButton *button, const char *kind)
{
    if (!button)
        return;
    button->setProperty("kind", QString::fromLatin1(kind));
    // QMessageBox::addButton 返回的按钮在创建时可能已经 polish 过；
    // 动态属性变化后必须重新 polish，kind="primary" 等样式才会生效。
    if (QStyle *style = button->style()) {
        style->unpolish(button);
        style->polish(button);
    }
    button->update();
    button->setCursor(Qt::PointingHandCursor);
}

void Theme::prepareMessageBox(QMessageBox *box)
{
    if (!box)
        return;
    // QMessageBox 对纯文本默认不一定开启换行。这里显式打开标题和说明标签的
    // wordWrap，让长预设名、长分辨率说明在固定舒适宽度内自动折行而不是裁切。
    if (QLabel *label = box->findChild<QLabel *>(QStringLiteral("qt_msgbox_label")))
        label->setWordWrap(true);
    if (QLabel *informative = box->findChild<QLabel *>(QStringLiteral("qt_msgbox_informativelabel")))
        informative->setWordWrap(true);
    polishWindow(box);
}

void Theme::polishWindow(QWidget *window)
{
#ifdef Q_OS_WIN
    if (!window)
        return;
    const HWND hwnd = reinterpret_cast<HWND>(window->winId());
    // DWMWA_WINDOW_CORNER_PREFERENCE = 33，DWMWCP_ROUND = 2。
    // Win11 上请求标准圆角；Win10 及更早系统会返回错误，这里直接忽略，保持原生行为。
    const DWORD preference = 2;
    DwmSetWindowAttribute(hwnd, 33, &preference, sizeof(preference));
#else
    Q_UNUSED(window)
#endif
}
