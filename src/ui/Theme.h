#pragma once

#include <QPixmap>
#include <QString>

class QApplication;
class QMessageBox;
class QPushButton;
class QWidget;

// 全程序共用的 Windows 11 Fluent 风格浅色主题。
//
// 样式集中放在这个文件，而不是散落在每个对话框里：
// - Fusion 风格 + 自定义 QSS，避免旧的 Windows 原生控件和 Fluent 圆角混搭；
// - Win11 浅色中性画布、Segoe UI Variable / 微软雅黑、#0067C0 强调色；
// - Fluent 的按钮底边、输入框底部聚焦线、圆角卡片和状态色；
// - 对话框只负责布局和设置 kind / state 动态属性，由 QSS 统一负责外观。
namespace Theme {

// 设置应用风格、字体、调色板和全局样式表。应在创建任何窗口前调用一次。
void apply(QApplication &app);

// 返回指定逻辑尺寸的应用图标位图，用于对话框头部。
QPixmap appPixmap(int logicalSize);

// 给按钮设置视觉角色："primary" / "secondary" / "danger" / "ghost"。
// 必须在按钮首次显示前调用（属性变化后 Qt 才会按样式表匹配）。
void setButtonKind(QPushButton *button, const char *kind);

// 在 QMessageBox 显示前统一处理：启用标题/说明文字换行，避免长模式或长预设名
// 被消息框单行裁切；同时应用 Win11 圆角。所有自建 QMessageBox 都应调用它。
void prepareMessageBox(QMessageBox *box);

// 在 Windows 11 上显式请求 DWM 圆角（Win10 或旧系统上调用失败会被安全忽略）。
// 原生标题栏仍由系统绘制，因此标题栏按钮、拖动、贴靠等行为保持 Win11 原生体验。
void polishWindow(QWidget *window);

} // namespace Theme
