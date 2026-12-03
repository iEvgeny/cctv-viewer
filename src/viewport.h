#ifndef VIEWPORT_H
#define VIEWPORT_H

#include <optional>

#include <QVariantAnimation>
#include <QQuickItem>

#include "qmlavpropertyhelpers.h"

class Viewport : public QQuickItem
{
    Q_OBJECT

    QMLAV_PROPERTY_CONST(QQuickItem *, contentItem);
    QMLAV_PROPERTY_DECL(bool, contentZoomEnabled, setContentZoomEnabled, contentZoomEnabledChanged) = false;

public:
    explicit Viewport(QQuickItem *parent = nullptr);

protected:
    void geometryChanged(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void itemChange(ItemChange change, const ItemChangeData &data) override;
    void wheelEvent(QWheelEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;

private:
    QPointF fractions(QPointF point) const;
    QRectF targetRect() const;
    void animateZoom(const QRectF &rect);
    void updateContentTransform();

    QRectF m_contentRect{0, 0, 1, 1};
    QVariantAnimation m_zoomAnimation;
    std::optional<QPointF> m_dragPosition;
};

#endif // VIEWPORT_H
