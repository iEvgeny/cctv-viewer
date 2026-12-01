#ifndef VIEWPORTLAYOUT_H
#define VIEWPORTLAYOUT_H

#include <vector>

#include <QList>
#include <QPointer>
#include <QVariantAnimation>
#include <QQmlComponent>
#include <QQuickItem>

#include "qmlavpropertyhelpers.h"
#include "viewportlayoutmodel.h"

class ViewportLayoutAttached;

class ViewportLayout : public QQuickItem
{
    Q_OBJECT

    QMLAV_PROPERTY_DECL(ViewportLayoutModel *, model, setModel, modelChanged) = nullptr;
    QMLAV_PROPERTY_DECL(QQmlComponent *, delegate, setDelegate, delegateChanged) = nullptr;
    QMLAV_PROPERTY_DECL(QSize, aspectRatio, setAspectRatio, aspectRatioChanged) = {16, 9};

    QMLAV_PROPERTY_DECL(int, currentIndex, setCurrentIndex, currentIndexChanged) = -1;
    QMLAV_PROPERTY_READONLY(QQuickItem *, currentItem, currentItemChanged) = nullptr;
    QMLAV_PROPERTY_DECL(int, fullScreenIndex, setFullScreenIndex, fullScreenIndexChanged) = -1;
    QMLAV_PROPERTY_READONLY(QQuickItem *, fullScreenItem, fullScreenItemChanged) = nullptr;
    QMLAV_PROPERTY_READONLY(QList<int>, selectedIndexes, selectedIndexesChanged);
    QMLAV_PROPERTY_READONLY(bool, multiSelection, multiSelectionChanged) = false;
    QMLAV_PROPERTY_READONLY(bool, mergeAvailable, mergeAvailableChanged) = false;

public:
    explicit ViewportLayout(QQuickItem *parent = nullptr);
    ~ViewportLayout() override;

    static ViewportLayoutAttached *qmlAttachedProperties(QObject *object);

    Q_INVOKABLE int indexAt(qreal x, qreal y) const;
    Q_INVOKABLE QQuickItem *itemAt(int index) const;

    Q_INVOKABLE void clearSelection();
    Q_INVOKABLE bool toggleFullScreen();
    Q_INVOKABLE bool toggleMerge();

protected:
    void componentComplete() override;
    void geometryChanged(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    void itemChange(ItemChange change, const ItemChangeData &data) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void mouseUngrabEvent() override;
    void updatePolish() override;

private:
    class DelegateData;

    struct Tile {
        QPersistentModelIndex index;
        QPointer<QQuickItem> item;
        QPointer<DelegateData> data;
    };

    class Viewports
    {
    public:
        void update(const ViewportLayoutModel *model);
        QRect rect(const QModelIndex &cell) const;

    private:
        QSize m_size;
        std::vector<QRect> m_rects;
    };

    class Geometry
    {
    public:
        void update(QSize cells, QSize aspectRatio, const QRectF &sceneRect, double dpr);
        void clear();
        QRectF rect(const QRect &cells) const;
        QPoint cellAt(QPointF position) const;

    private:
        std::vector<double> m_x;
        std::vector<double> m_y;
    };

    struct FullScreen {
        void cancelTransition();
        // Returns true while the animation controls the geometry of the tile.
        bool animate(const Tile &tile, const QRectF &geometry);

        QPersistentModelIndex index;
        QPersistentModelIndex transition;
        QVariantAnimation animation;
    };

    struct Selection {
        void set(const ViewportLayout &layout, QModelIndex from, QModelIndex to);

        QPersistentModelIndex start;
        QPersistentModelIndex end;
        QPersistentModelIndex current;
        QRect bounds;
        bool multi = false;
        bool mergeAvailable = false;
        bool dragging = false;
    };

    void watchAncestorPosition();
    void scheduleLayout();
    void scheduleSync();

    void updateViewports();
    void syncDelegates();
    void createDelegate(Tile &tile, const QModelIndex &index);
    void layoutDelegates();

    QModelIndex cellAtPosition(QPointF position) const;
    QModelIndex anchorIndex(const QModelIndex &index) const;
    QQuickItem *findDelegate(const QModelIndex &anchor) const;

    QModelIndex fullScreenAnchor(const QModelIndex &index) const;
    bool enterFullScreen(const QModelIndex &index);
    bool toggleFullScreen(const QModelIndex &index);
    void exitFullScreen();
    void requestFullScreenTransition(const QModelIndex &index);

    QModelIndex focusedCell() const;
    void watchFocus(QQuickWindow *window);
    void updateFocusSelection();
    void setSelection(QModelIndex start, QModelIndex end);
    QList<int> computeSelectedIndexes() const;
    void refreshState();

    std::vector<Tile> m_tiles;
    int m_tileColumns = 0;
    Viewports m_viewports;
    Geometry m_geometry;
    FullScreen m_fullScreen;
    Selection m_selection;

    QMetaObject::Connection m_focusConnection;
    std::vector<QMetaObject::Connection> m_ancestorConnections;
    bool m_syncPending = true;
    bool m_layoutPending = true;
    bool m_replaceDelegates = false;

    friend class ViewportLayoutAttached;
};

class ViewportLayoutAttached : public QObject
{
    Q_OBJECT

    // The layout owns its delegates, so it outlives the attached objects that found it.
    QMLAV_PROPERTY_CONST(ViewportLayout *, layout) = nullptr;
    QMLAV_PROPERTY_READONLY(bool, isCurrentItem, isCurrentItemChanged) = false;
    QMLAV_PROPERTY_READONLY(bool, selected, selectedChanged) = false;
    QMLAV_PROPERTY_DECL(bool, fullScreen, setFullScreen, fullScreenChanged) = false;

public:
    explicit ViewportLayoutAttached(QObject *parent = nullptr);
    ~ViewportLayoutAttached() override;

private:
    void setState(bool isCurrent, bool selected, bool fullScreen);
    void notifyState();

    QPointer<ViewportLayout::DelegateData> m_data;
    bool m_isCurrentItemDirty = false;
    bool m_selectedDirty = false;
    bool m_fullScreenDirty = false;

    friend class ViewportLayout;
};

QML_DECLARE_TYPEINFO(ViewportLayout, QML_HAS_ATTACHED_PROPERTIES)

#endif // VIEWPORTLAYOUT_H
