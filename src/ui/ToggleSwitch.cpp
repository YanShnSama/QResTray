#include "ToggleSwitch.h"

#include <QColor>
#include <QEasingCurve>
#include <QEvent>
#include <QPainter>
#include <QPen>
#include <QPropertyAnimation>
#include <QSignalBlocker>

ToggleSwitch::ToggleSwitch(QWidget *parent)
    : QAbstractButton(parent)
{
    setCheckable(true);
    setFocusPolicy(Qt::StrongFocus);
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_Hover, true);
    setFixedSize(sizeHint());

    m_animation = new QPropertyAnimation(this, "thumbPosition", this);
    m_animation->setDuration(130);
    m_animation->setEasingCurve(QEasingCurve::OutCubic);

    connect(this, &QAbstractButton::toggled, this, &ToggleSwitch::animateToState);
}

void ToggleSwitch::setThumbPosition(qreal position)
{
    position = qBound<qreal>(0.0, position, 1.0);
    if (qFuzzyCompare(m_thumbPosition + 1.0, position + 1.0))
        return;
    m_thumbPosition = position;
    update();
}

void ToggleSwitch::setCheckedImmediately(bool checked)
{
    const QSignalBlocker blocker(this);
    setChecked(checked);
    m_animation->stop();
    setThumbPosition(checked ? 1.0 : 0.0);
    update();
}

void ToggleSwitch::animateToState(bool checked)
{
    m_animation->stop();
    m_animation->setStartValue(m_thumbPosition);
    m_animation->setEndValue(checked ? 1.0 : 0.0);
    m_animation->start();
}

void ToggleSwitch::enterEvent(QEvent *event)
{
    QAbstractButton::enterEvent(event);
    update();
}

void ToggleSwitch::leaveEvent(QEvent *event)
{
    QAbstractButton::leaveEvent(event);
    update();
}

bool ToggleSwitch::hitButton(const QPoint &position) const
{
    // 整个控件都是可点击区域，而不只是滑块本身。
    return rect().contains(position);
}

void ToggleSwitch::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const bool enabled = isEnabled();
    const bool checked = isChecked();
    const bool hovered = underMouse();
    const bool pressed = isDown();

    // 外框留出 1px 焦点描边空间；轨道在 48x28 内为 42x20，滑块直径 14。
    const QRectF track = QRectF(rect()).adjusted(3.0, 4.0, -3.0, -4.0);
    const qreal radius = track.height() / 2.0;

    QColor trackColor;
    QColor borderColor;
    QColor knobColor;
    if (!enabled) {
        trackColor = checked ? QColor(QStringLiteral("#B7D4EA")) : QColor(QStringLiteral("#F1F1F1"));
        borderColor = checked ? trackColor : QColor(QStringLiteral("#E3E3E3"));
        knobColor = checked ? QColor(QStringLiteral("#F9F9F9")) : QColor(QStringLiteral("#B8B8B8"));
    } else if (checked) {
        trackColor = pressed ? QColor(QStringLiteral("#005A9E"))
                             : (hovered ? QColor(QStringLiteral("#1975C5"))
                                        : QColor(QStringLiteral("#0067C0")));
        borderColor = trackColor;
        knobColor = QColor(QStringLiteral("#FFFFFF"));
    } else {
        trackColor = pressed ? QColor(QStringLiteral("#E0E0E0"))
                             : (hovered ? QColor(QStringLiteral("#F0F0F0"))
                                        : QColor(QStringLiteral("#E7E7E7")));
        borderColor = hovered ? QColor(QStringLiteral("#9A9A9A")) : QColor(QStringLiteral("#C5C5C5"));
        knobColor = QColor(QStringLiteral("#5C5C5C"));
    }

    painter.setPen(QPen(borderColor, 1.0));
    painter.setBrush(trackColor);
    painter.drawRoundedRect(track, radius, radius);

    const qreal knobDiameter = track.height() - 6.0;
    const qreal minX = track.left() + 3.0;
    const qreal maxX = track.right() - 3.0 - knobDiameter;
    const qreal knobX = minX + (maxX - minX) * m_thumbPosition;
    const QRectF knob(knobX, track.top() + 3.0, knobDiameter, knobDiameter);
    painter.setPen(Qt::NoPen);
    painter.setBrush(knobColor);
    painter.drawEllipse(knob);

    if (hasFocus()) {
        const QColor focusColor = enabled ? QColor(QStringLiteral("#005A9E")) : QColor(QStringLiteral("#9A9A9A"));
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(focusColor, 1.2));
        painter.drawRoundedRect(QRectF(rect()).adjusted(0.8, 0.8, -0.8, -0.8), height() / 2.0, height() / 2.0);
    }
}
