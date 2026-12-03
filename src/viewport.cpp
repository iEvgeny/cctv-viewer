#include "viewport.h"

#include <algorithm>
#include <utility>

#include <QMouseEvent>
#include <QWheelEvent>

#include "viewportlayout.h"

namespace {

QPointF boundedOffset(QPointF offset, qreal scale)
{
    return {std::clamp(offset.x(), 1 - scale, qreal(0)), std::clamp(offset.y(), 1 - scale, qreal(0))};
}

} // namespace

Viewport::Viewport(QQuickItem *parent)
    : QQuickItem(parent)
    , m_contentItem(new QQuickItem(this))
{
    setFlag(ItemIsFocusScope);
    setClip(true);
    setAcceptedMouseButtons(Qt::LeftButton);
    m_contentItem->setTransformOrigin(TopLeft);
    m_zoomAnimation.setDuration(100);
    m_zoomAnimation.setEasingCurve(QEasingCurve::OutQuad);
    connect(&m_zoomAnimation, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        if (m_zoomAnimation.state() == QAbstractAnimation::Running) {
            m_contentRect = value.toRectF();
            updateContentTransform();
        }
    });
}

void Viewport::setContentZoomEnabled(bool enabled)
{
    if (m_contentZoomEnabled == enabled) {
        return;
    }
    m_contentZoomEnabled = enabled;
    if (!enabled) {
        m_dragPosition.reset();
        animateZoom({0, 0, 1, 1});
    }
    emit contentZoomEnabledChanged(enabled);
}

void Viewport::geometryChanged(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChanged(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        m_contentItem->setSize(newGeometry.size());
        updateContentTransform();
    }
}

void Viewport::itemChange(ItemChange change, const ItemChangeData &data)
{
    QQuickItem::itemChange(change, data);
    if (change == ItemVisibleHasChanged && !data.boolValue) {
        m_dragPosition.reset();
        m_zoomAnimation.stop();
        m_contentRect = {0, 0, 1, 1};
        updateContentTransform();
    }
}

void Viewport::wheelEvent(QWheelEvent *event)
{
    event->ignore();
    const int delta = event->angleDelta().y();
    if (!(event->modifiers() & Qt::ControlModifier) || delta == 0 || size().isEmpty()) {
        return;
    }

    auto *attached = qobject_cast<ViewportLayoutAttached *>(qmlAttachedPropertiesObject<ViewportLayout>(this));
    if (!m_contentZoomEnabled) {
        if (delta < 0 || !attached) {
            return;
        }
        attached->setFullScreen(true);
        if (attached->fullScreen()) {
            forceActiveFocus();
            event->accept();
        }
        return;
    }

    event->accept();
    const QRectF previous = targetRect();
    if (delta < 0 && previous.width() <= 1) {
        if (attached && attached->fullScreen()) {
            attached->layout()->clearSelection();
        }
        return;
    }

    // One wheel notch is 120 units and changes the scale by 10%
    const qreal scale = std::clamp(previous.width() * (1 + delta / 1200.0), 1.0, 10.0);
    if (qFuzzyCompare(scale, previous.width())) {
        return;
    }
#if QT_VERSION < QT_VERSION_CHECK(5, 15, 0)
    const QPointF anchor = fractions(event->posF());
#else
    const QPointF anchor = fractions(event->position());
#endif
    const QPointF offset = anchor - (anchor - previous.topLeft()) * (scale / previous.width());
    m_dragPosition.reset();
    animateZoom({boundedOffset(offset, scale), QSizeF(scale, scale)});
}

void Viewport::mousePressEvent(QMouseEvent *event)
{
    const bool pan = (event->modifiers() & Qt::ControlModifier) && m_contentZoomEnabled
        && m_contentRect.width() > 1 && targetRect().width() > 1;
    event->setAccepted(pan);
    if (pan) {
        m_zoomAnimation.stop();
        m_dragPosition = event->windowPos();
        forceActiveFocus();
    }
}

void Viewport::mouseDoubleClickEvent(QMouseEvent *event)
{
    // QQuickItem accepts double-clicks by default, even if it ignored the press
    mousePressEvent(event);
}

void Viewport::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_dragPosition || !(event->buttons() & Qt::LeftButton) || !(event->modifiers() & Qt::ControlModifier)
        || size().isEmpty()) {
        m_dragPosition.reset();
        event->ignore();
        return;
    }
    const QPointF previous = std::exchange(*m_dragPosition, event->windowPos());
    const QPointF offset = m_contentRect.topLeft() + fractions(event->windowPos() - previous);
    m_contentRect.moveTopLeft(boundedOffset(offset, m_contentRect.width()));
    updateContentTransform();
    event->accept();
}

void Viewport::mouseReleaseEvent(QMouseEvent *event)
{
    m_dragPosition.reset();
    event->accept();
}

void Viewport::mouseUngrabEvent()
{
    m_dragPosition.reset();
    QQuickItem::mouseUngrabEvent();
}

QPointF Viewport::fractions(QPointF point) const
{
    return {point.x() / width(), point.y() / height()};
}

QRectF Viewport::targetRect() const
{
    return m_zoomAnimation.state() == QAbstractAnimation::Running ? m_zoomAnimation.endValue().toRectF() : m_contentRect;
}

void Viewport::animateZoom(const QRectF &rect)
{
    if (rect != targetRect()) {
        m_zoomAnimation.stop();
        m_zoomAnimation.setStartValue(m_contentRect);
        m_zoomAnimation.setEndValue(rect);
        m_zoomAnimation.start();
    }
}

void Viewport::updateContentTransform()
{
    m_contentItem->setScale(m_contentRect.width());
    m_contentItem->setPosition({m_contentRect.x() * width(), m_contentRect.y() * height()});
}
