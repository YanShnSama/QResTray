#pragma once

#include <QAbstractButton>
#include <QSize>

class QPropertyAnimation;
class QEvent;

// Win11 风格开关（ToggleSwitch）。
//
// 继承 QAbstractButton，因此天然支持鼠标点击、Space 键切换、setChecked/isChecked、
// QSignalSpy 的 toggled 信号以及可访问性名称；paintEvent 自行绘制圆角轨道与滑块，
// 并通过属性动画让滑块在 130 ms 内平滑移动。尺寸固定为 48 x 28 逻辑像素。
class ToggleSwitch final : public QAbstractButton
{
    Q_OBJECT
    Q_PROPERTY(qreal thumbPosition READ thumbPosition WRITE setThumbPosition)

public:
    explicit ToggleSwitch(QWidget *parent = nullptr);

    QSize sizeHint() const override { return QSize(48, 28); }
    qreal thumbPosition() const { return m_thumbPosition; }
    void setThumbPosition(qreal position);

    // 初始化时直接设置状态且不播放动画；用于从配置回填开关。
    void setCheckedImmediately(bool checked);

protected:
    void paintEvent(QPaintEvent *event) override;
    void enterEvent(QEvent *event) override;
    void leaveEvent(QEvent *event) override;
    bool hitButton(const QPoint &position) const override;

private slots:
    void animateToState(bool checked);

private:
    qreal m_thumbPosition = 0.0;
    QPropertyAnimation *m_animation = nullptr;
};
