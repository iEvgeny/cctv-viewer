#include "viewportlayout.h"

#include <cmath>

#include <algorithm>
#include <optional>
#include <utility>

#include <QKeyEvent>
#include <QMouseEvent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQmlInfo>
#include <QQuickWindow>

namespace {

// The model can invalidate a persistent index behind the layout's back. Such an index is no longer
// valid, but it is not null either: the layout still has to reset it and notify about the change.
bool isNull(const QPersistentModelIndex &index)
{
    return index == QPersistentModelIndex{};
}

void setDelegateGeometry(QQuickItem *item, const QRectF &geometry)
{
    item->setPosition(geometry.topLeft());
    item->setSize(geometry.size());
}

int tileOffset(const QModelIndex &index, int columns)
{
    return index.row() * columns + index.column();
}

std::optional<QPoint> adjacentCell(int arrowKey, QPoint cell, const QRect &viewport)
{
    switch (arrowKey) {
    case Qt::Key_Left:
        return QPoint{viewport.left() - 1, cell.y()};
    case Qt::Key_Right:
        return QPoint{viewport.right() + 1, cell.y()};
    case Qt::Key_Up:
        return QPoint{cell.x(), viewport.top() - 1};
    case Qt::Key_Down:
        return QPoint{cell.x(), viewport.bottom() + 1};
    default:
        return std::nullopt;
    }
}

template<typename T>
bool assign(T &target, const T &value)
{
    return std::exchange(target, value) != value;
}

bool canToggleMerge(const ViewportLayoutModel *model, const QRect &cells)
{
    if (!model) {
        return false;
    }
    const bool mergesAll = cells.size() == model->size() && model->canMerge(cells);
    return !mergesAll && model->canToggleMerge(cells);
}

void setEdges(std::vector<double> &edges, int cells, double origin, double offset, double length, double dpr)
{
    // Round exact half-pixels toward positive infinity, including negative origins.
    const int first = static_cast<int>(std::floor((origin + offset) * dpr + 0.5));
    const int last = static_cast<int>(std::floor((origin + offset + length) * dpr + 0.5));
    const int pixels = last - first;
    edges.resize(cells + 1);
    for (int i = 0; i <= cells; ++i) {
        const int edge = first + (pixels * i + cells / 2) / cells;
        edges[i] = edge / dpr - origin;
    }
}

int cellIndex(const std::vector<double> &edges, double position)
{
    if (edges.empty() || !(position >= edges.front() && position < edges.back())) {
        return -1;
    }
    return static_cast<int>(std::upper_bound(edges.cbegin(), edges.cend(), position) - edges.cbegin()) - 1;
}

} // namespace

class ViewportLayout::DelegateData : public QObject
{
public:
    DelegateData(ViewportLayout *layout, QQmlContext *context, const QModelIndex &index)
        : QObject(context)
        , m_layout(layout)
        , m_context(context)
    {
        sync(index);
    }

    ViewportLayout *layout() const { return m_layout; }
    QModelIndex index() const { return m_index; }

    void sync(const QModelIndex &index)
    {
        m_index = index;
        auto *model = m_layout ? m_layout->model() : nullptr;
        setContextProperty(QStringLiteral("index"), model ? model->flatIndex(index) : -1);
        setContextProperty(QStringLiteral("row"), index.row());
        setContextProperty(QStringLiteral("column"), index.column());
        setItem(model ? model->get(index) : nullptr);
    }

    void attach(ViewportLayoutAttached *attached)
    {
        m_attached.push_back(attached);
        attached->m_layout = m_layout;
        attached->m_data = this;
        updateAttachedState();
        attached->notifyState();
    }

    void updateAttachedState()
    {
        if (!m_layout) {
            return;
        }
        const auto &selection = m_layout->m_selection;
        const auto &fullScreen = m_layout->m_fullScreen.index;
        const bool isCurrent = selection.current.isValid() && m_index == selection.current;
        const bool selected = selection.bounds.isValid()
            && selection.bounds.contains(QPoint(m_index.column(), m_index.row()));
        const bool isFullScreen = fullScreen.isValid() && m_index == fullScreen;
        for (const auto &attached : m_attached) {
            if (attached) {
                attached->setState(isCurrent, selected, isFullScreen);
            }
        }
    }

    void notifyAttachedState()
    {
        // A handler can attach another object to the delegate.
        for (std::size_t i = 0; i < m_attached.size(); ++i) {
            if (m_attached[i]) {
                m_attached[i]->notifyState();
            }
        }
    }

private:
    // Every write re-evaluates the bindings that read the context property, changed or not.
    void setContextProperty(const QString &name, const QVariant &value)
    {
        if (m_context->contextProperty(name) != value) {
            m_context->setContextProperty(name, value);
        }
    }

    void setItem(ViewportLayoutItem *item)
    {
        // The delegate is retired on the next sync and can outlive its item. An empty item
        // keeps the bindings to its properties resolvable until then.
        if (!item) {
            if (!m_emptyItem) {
                m_emptyItem = new ViewportLayoutItem(this);
            }
            item = m_emptyItem;
        }
        if (m_item == item) {
            return;
        }
        if (m_item) {
            m_item->disconnect(this);
        }
        m_item = item;
        // Connected ahead of the context: it watches the object too, and would null `model` first.
        if (item != m_emptyItem) {
            connect(item, &QObject::destroyed, this, [this] {
                setItem(nullptr);
            });
        }
        // The context is already invalid while the enclosing component is being destroyed.
        // `model` goes first: a new context object re-evaluates every binding of the delegate.
        if (m_context->isValid()) {
            m_context->setContextProperty(QStringLiteral("model"), item);
            m_context->setContextObject(item);
        }
    }

    QPointer<ViewportLayout> m_layout;
    QQmlContext *m_context;
    QPointer<ViewportLayoutItem> m_item;
    ViewportLayoutItem *m_emptyItem = nullptr;
    QPersistentModelIndex m_index;
    std::vector<QPointer<ViewportLayoutAttached>> m_attached;
};

ViewportLayoutAttached::ViewportLayoutAttached(QObject *parent)
    : QObject(parent)
{
    for (QObject *obj = parent; obj; obj = obj->parent()) {
        for (QQmlContext *ctx = qmlContext(obj); ctx; ctx = ctx->parentContext()) {
            for (QObject *child : ctx->children()) {
                if (auto *data = dynamic_cast<ViewportLayout::DelegateData *>(child)) {
                    data->attach(this);
                    return;
                }
            }
        }
    }
}

ViewportLayoutAttached::~ViewportLayoutAttached() = default;

void ViewportLayoutAttached::setFullScreen(bool fullScreen)
{
    if (!m_layout || !m_data || !m_layout->model()) {
        return;
    }
    const QModelIndex idx = m_data->index();
    if (!idx.isValid()) {
        return;
    }
    if (fullScreen) {
        m_layout->enterFullScreen(idx);
    } else if (m_layout->anchorIndex(idx) == m_layout->m_fullScreen.index) {
        m_layout->exitFullScreen();
    }
}

void ViewportLayoutAttached::setState(bool isCurrent, bool selected, bool fullScreen)
{
    m_isCurrentItemDirty |= m_isCurrentItem != isCurrent;
    m_selectedDirty |= m_selected != selected;
    m_fullScreenDirty |= m_fullScreen != fullScreen;

    m_isCurrentItem = isCurrent;
    m_selected = selected;
    m_fullScreen = fullScreen;
}

void ViewportLayoutAttached::notifyState()
{
    if (std::exchange(m_isCurrentItemDirty, false)) {
        emit isCurrentItemChanged(m_isCurrentItem);
    }
    if (std::exchange(m_selectedDirty, false)) {
        emit selectedChanged(m_selected);
    }
    if (std::exchange(m_fullScreenDirty, false)) {
        emit fullScreenChanged(m_fullScreen);
    }
}

ViewportLayoutAttached *ViewportLayout::qmlAttachedProperties(QObject *object)
{
    return new ViewportLayoutAttached(object);
}

void ViewportLayout::Viewports::update(const ViewportLayoutModel *model)
{
    m_size = model ? model->size() : QSize(0, 0);
    const int columns = m_size.width();
    m_rects.assign(columns * m_size.height(), QRect());
    for (int row = 0; row < m_size.height(); ++row) {
        for (int column = 0; column < columns; ++column) {
            if (m_rects[row * columns + column].isValid()) {
                continue;
            }
            const QRect cells(QPoint(column, row), model->span(model->index(row, column)));
            Q_ASSERT(QRect(QPoint(), m_size).contains(cells));
            for (int r = cells.top(); r <= cells.bottom(); ++r) {
                for (int c = cells.left(); c <= cells.right(); ++c) {
                    Q_ASSERT(!m_rects[r * columns + c].isValid());
                    m_rects[r * columns + c] = cells;
                }
            }
        }
    }
}

QRect ViewportLayout::Viewports::rect(const QModelIndex &cell) const
{
    const bool inside = cell.isValid() && cell.row() < m_size.height() && cell.column() < m_size.width();
    return inside ? m_rects[cell.row() * m_size.width() + cell.column()] : QRect();
}

void ViewportLayout::Geometry::update(QSize cells, QSize aspectRatio, const QRectF &sceneRect, double dpr)
{
    const QSizeF ideal(static_cast<double>(cells.width()) * aspectRatio.width(),
                       static_cast<double>(cells.height()) * aspectRatio.height());
    const QSizeF fitted = ideal.scaled(sceneRect.size(), Qt::KeepAspectRatio);
    setEdges(m_x, cells.width(), sceneRect.x(), (sceneRect.width() - fitted.width()) / 2, fitted.width(), dpr);
    setEdges(m_y, cells.height(), sceneRect.y(), (sceneRect.height() - fitted.height()) / 2, fitted.height(), dpr);
}

void ViewportLayout::Geometry::clear()
{
    m_x.clear();
    m_y.clear();
}

QRectF ViewportLayout::Geometry::rect(const QRect &cells) const
{
    return QRectF(QPointF(m_x.at(cells.left()), m_y.at(cells.top())),
                  QPointF(m_x.at(cells.right() + 1), m_y.at(cells.bottom() + 1)));
}

QPoint ViewportLayout::Geometry::cellAt(QPointF position) const
{
    return {cellIndex(m_x, position.x()), cellIndex(m_y, position.y())};
}

void ViewportLayout::FullScreen::cancelTransition()
{
    animation.stop();
    transition = QPersistentModelIndex{};
}

bool ViewportLayout::FullScreen::animate(const Tile &tile, const QRectF &geometry)
{
    if (tile.index != transition) {
        return false;
    }
    if (animation.state() == QAbstractAnimation::Running) {
        if (animation.endValue().toRectF() == geometry) {
            return true;
        }
        cancelTransition();
        return false;
    }

    const QRectF start(tile.item->position(), tile.item->size());
    if (start.isEmpty() || start == geometry) {
        cancelTransition();
        return false;
    }
    // Keep the tile in front of its neighbours until a collapse has finished.
    tile.item->setZ(1);
    animation.setStartValue(start);
    animation.setEndValue(geometry);
    animation.start();
    return true;
}

void ViewportLayout::Selection::set(const ViewportLayout &layout, QModelIndex from, QModelIndex to)
{
    const QRect first = layout.m_viewports.rect(from);
    const QRect last = first.isValid() ? layout.m_viewports.rect(to) : QRect{};
    start = first.isValid() ? from : QModelIndex{};
    end = last.isValid() ? to : QModelIndex(start);
    current = layout.anchorIndex(from);
    bounds = last.isValid() ? first.united(last) : first;
    multi = last.isValid() && first != last;
    mergeAvailable = canToggleMerge(layout.m_model, bounds);
}

ViewportLayout::ViewportLayout(QQuickItem *parent) : QQuickItem(parent)
{
    setFlag(ItemIsFocusScope);
    setAcceptedMouseButtons(Qt::LeftButton);
    auto &animation = m_fullScreen.animation;
    animation.setDuration(250);
    connect(&animation, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
        auto *item = findDelegate(m_fullScreen.transition);
        if (item && m_fullScreen.animation.state() == QAbstractAnimation::Running) {
            setDelegateGeometry(item, value.toRectF());
        }
    });
    connect(&animation, &QVariantAnimation::finished, this, [this] {
        const auto index = std::exchange(m_fullScreen.transition, QPersistentModelIndex{});
        if (auto *item = findDelegate(index)) {
            setDelegateGeometry(item, m_fullScreen.animation.endValue().toRectF());
            item->setZ(index == m_fullScreen.index ? 1 : 0);
        }
    });
    if (parent) {
        watchFocus(window());
        watchAncestorPosition();
    }
}

ViewportLayout::~ViewportLayout()
{
    m_fullScreen.cancelTransition();
    // QQuickItem can change the window's focus while detaching in its destructor.
    disconnect(m_focusConnection);
}

void ViewportLayout::setModel(ViewportLayoutModel *model)
{
    if (m_model == model) {
        return;
    }
    if (m_model) {
        disconnect(m_model, nullptr, this, nullptr);
    }
    m_model = model;
    if (model) {
        connect(model, &ViewportLayoutModel::sizeChanged, this, &ViewportLayout::updateViewports);
        connect(model, &ViewportLayoutModel::spansChanged, this, &ViewportLayout::updateViewports);
        connect(model, &QObject::destroyed, this, [this] {
            setModel(nullptr);
        });
    }
    m_fullScreen.index = QPersistentModelIndex{};
    m_selection.set(*this, {}, {});
    updateViewports();
    emit modelChanged(m_model);
}

void ViewportLayout::setDelegate(QQmlComponent *delegate)
{
    if (m_delegate == delegate) {
        return;
    }
    if (m_delegate) {
        disconnect(m_delegate, nullptr, this, nullptr);
    }
    m_delegate = delegate;
    if (delegate) {
        connect(delegate, &QQmlComponent::statusChanged, this, &ViewportLayout::scheduleSync);
        connect(delegate, &QObject::destroyed, this, [this] {
            setDelegate(nullptr);
        });
    }
    m_replaceDelegates = true;
    scheduleSync();
    emit delegateChanged(m_delegate);
}

void ViewportLayout::setAspectRatio(QSize aspectRatio)
{
    if (m_aspectRatio == aspectRatio) {
        return;
    }
    m_aspectRatio = aspectRatio;
    scheduleLayout();
    setSelection(m_selection.start, m_selection.start);
    emit aspectRatioChanged(m_aspectRatio);
}

int ViewportLayout::indexAt(qreal x, qreal y) const
{
    if (!m_model) {
        return -1;
    }
    return m_model->flatIndex(anchorIndex(cellAtPosition(QPointF(x, y))));
}

QQuickItem *ViewportLayout::itemAt(int index) const
{
    if (!m_model) {
        return nullptr;
    }
    return findDelegate(anchorIndex(m_model->modelIndex(index)));
}

void ViewportLayout::setCurrentIndex(int index)
{
    if (index < 0) {
        clearSelection();
        return;
    }
    if (!m_model) {
        return;
    }
    const QModelIndex cell = m_model->modelIndex(index);
    const QModelIndex anchor = anchorIndex(cell);
    if (!anchor.isValid()) {
        return;
    }
    if (m_fullScreen.index.isValid() && m_fullScreen.index != anchor) {
        exitFullScreen();
    }
    setSelection(cell, cell);
    if (auto *delegate = findDelegate(anchor)) {
        delegate->setFocus(true);
    }
}

void ViewportLayout::setFullScreenIndex(int index)
{
    if (index < 0) {
        exitFullScreen();
        return;
    }
    if (!m_model) {
        return;
    }
    enterFullScreen(m_model->modelIndex(index));
}

QModelIndex ViewportLayout::cellAtPosition(QPointF position) const
{
    if (!m_model || m_layoutPending) {
        return {};
    }
    if (m_fullScreen.index.isValid()) {
        return boundingRect().contains(position) ? QModelIndex(m_fullScreen.index) : QModelIndex{};
    }
    if (m_fullScreen.animation.state() == QAbstractAnimation::Running) {
        const auto *item = findDelegate(m_fullScreen.transition);
        if (item && QRectF(item->position(), item->size()).contains(position)) {
            return m_fullScreen.transition;
        }
    }
    const QPoint cell = m_geometry.cellAt(position);
    return m_model->index(cell.y(), cell.x());
}

QModelIndex ViewportLayout::anchorIndex(const QModelIndex &index) const
{
    const QRect cells = m_viewports.rect(index);
    return cells.isValid() ? m_model->index(cells.top(), cells.left()) : QModelIndex{};
}

QQuickItem *ViewportLayout::findDelegate(const QModelIndex &anchor) const
{
    const int offset = tileOffset(anchor, m_tileColumns);
    if (!anchor.isValid() || anchor.column() >= m_tileColumns || offset >= static_cast<int>(m_tiles.size())) {
        return nullptr;
    }
    const auto &tile = m_tiles[offset];
    return tile.index == anchor ? tile.item.data() : nullptr;
}

QModelIndex ViewportLayout::fullScreenAnchor(const QModelIndex &index) const
{
    if (!isVisible() || !m_model) {
        return {};
    }
    const auto anchor = anchorIndex(index);
    const bool alone = m_viewports.rect(anchor).size() == m_model->size();
    return !alone && findDelegate(anchor) ? anchor : QModelIndex{};
}

bool ViewportLayout::enterFullScreen(const QModelIndex &index)
{
    const auto anchor = fullScreenAnchor(index);
    if (!anchor.isValid()) {
        return false;
    }
    if (m_fullScreen.index != anchor) {
        requestFullScreenTransition(anchor);
        m_fullScreen.index = anchor;
        scheduleLayout();
        m_selection.set(*this, m_selection.start, m_selection.start);
        // The expanded viewport covers the others. Take the focus from a covered one before
        // the state is announced: the selection follows the focus.
        auto *delegate = findDelegate(anchor);
        if (scopedFocusItem() && scopedFocusItem() != delegate) {
            delegate->setFocus(true);
        }
        refreshState();
    }
    return true;
}

void ViewportLayout::clearSelection()
{
    exitFullScreen();
    if (auto *scoped = scopedFocusItem()) {
        scoped->setFocus(false);
    }
    setSelection({}, {});
}

bool ViewportLayout::toggleFullScreen()
{
    return m_selection.current.isValid() && toggleFullScreen(m_selection.current);
}

bool ViewportLayout::toggleFullScreen(const QModelIndex &index)
{
    if (m_fullScreen.index.isValid() && m_fullScreen.index == anchorIndex(index)) {
        exitFullScreen();
        return true;
    }
    return enterFullScreen(index);
}

void ViewportLayout::exitFullScreen()
{
    if (isNull(m_fullScreen.index)) {
        return;
    }
    requestFullScreenTransition(m_fullScreen.index);
    m_fullScreen.index = QPersistentModelIndex{};
    scheduleLayout();
    refreshState();
}

void ViewportLayout::requestFullScreenTransition(const QModelIndex &index)
{
    m_fullScreen.cancelTransition();
    if (isVisible() && findDelegate(index)) {
        m_fullScreen.transition = index;
    }
}

bool ViewportLayout::toggleMerge()
{
    return canToggleMerge(m_model, m_selection.bounds) && m_model->toggleMerge(m_selection.bounds);
}

QModelIndex ViewportLayout::focusedCell() const
{
    const auto *focused = window() ? window()->activeFocusItem() : nullptr;
    while (focused && focused != this && focused->parentItem() != this) {
        focused = focused->parentItem();
    }
    if (!focused || focused == this) {
        return {};
    }

    if (findDelegate(anchorIndex(m_selection.start)) == focused) {
        return m_selection.start;
    }
    // Focus may have moved to another delegate without a layout navigation event.
    const auto tile = std::find_if(m_tiles.cbegin(), m_tiles.cend(), [focused](const Tile &tile) {
        return tile.item == focused;
    });
    return tile != m_tiles.cend() ? QModelIndex(tile->index) : QModelIndex{};
}

void ViewportLayout::watchFocus(QQuickWindow *window)
{
    disconnect(m_focusConnection);
    if (window) {
        m_focusConnection = connect(window, &QQuickWindow::activeFocusItemChanged, this, &ViewportLayout::updateFocusSelection);
    }
    updateFocusSelection();
}

void ViewportLayout::updateFocusSelection()
{
    if (m_syncPending || !isVisible()) {
        return;
    }
    const auto cell = focusedCell();
    if (cell.isValid()) {
        const auto anchor = anchorIndex(cell);
        if (m_fullScreen.index.isValid() && m_fullScreen.index != anchor) {
            exitFullScreen();
        }
        if (anchor != m_selection.current) {
            setSelection(cell, cell);
        }
    } else if (m_tiles.size() == 1 && m_tiles.front().item) {
        if (!m_selection.current.isValid()) {
            setSelection(m_tiles.front().index, m_tiles.front().index);
        }
    } else if (window() && window()->activeFocusItem() == this) {
        setSelection({}, {});
    }
}

void ViewportLayout::setSelection(QModelIndex start, QModelIndex end)
{
    m_selection.set(*this, start, end);
    refreshState();
}

QList<int> ViewportLayout::computeSelectedIndexes() const
{
    QList<int> result;
    if (!m_model || !m_selection.bounds.isValid()) {
        return result;
    }
    const QRect active(QPoint(0, 0), m_model->size());
    const QRect clipped = m_selection.bounds.intersected(active);
    if (clipped.isEmpty()) {
        return result;
    }
    for (int r = clipped.top(); r <= clipped.bottom(); ++r) {
        for (int c = clipped.left(); c <= clipped.right(); ++c) {
            const auto idx = m_model->index(r, c);
            if (anchorIndex(idx) == idx) {
                result.append(m_model->flatIndex(idx));
            }
        }
    }
    return result;
}

void ViewportLayout::refreshState()
{
    // A binding can combine the properties of the layout with the attached ones, and it is
    // evaluated on the first signal. Update all of the state before notifying about any of it.
    for (const auto &tile : m_tiles) {
        if (tile.data) {
            tile.data->updateAttachedState();
        }
    }
    const bool currentIndexDiff = assign(m_currentIndex, m_model ? m_model->flatIndex(m_selection.current) : -1);
    const bool currentItemDiff = assign(m_currentItem,
                                        m_currentIndex >= 0 ? findDelegate(m_selection.current) : nullptr);
    const bool fullScreenIndexDiff = assign(m_fullScreenIndex, m_model ? m_model->flatIndex(m_fullScreen.index) : -1);
    const bool fullScreenItemDiff = assign(m_fullScreenItem,
                                           m_fullScreenIndex >= 0 ? findDelegate(m_fullScreen.index) : nullptr);
    const bool selectedIndexesDiff = assign(m_selectedIndexes, computeSelectedIndexes());
    const bool multiSelectionDiff = assign(m_multiSelection, m_selection.multi);
    const bool mergeAvailableDiff = assign(m_mergeAvailable, m_selection.mergeAvailable);

    for (const auto &tile : m_tiles) {
        if (tile.data) {
            tile.data->notifyAttachedState();
        }
    }
    if (currentIndexDiff) {
        emit currentIndexChanged(m_currentIndex);
    }
    if (currentItemDiff) {
        emit currentItemChanged(m_currentItem);
    }
    if (fullScreenIndexDiff) {
        emit fullScreenIndexChanged(m_fullScreenIndex);
    }
    if (fullScreenItemDiff) {
        emit fullScreenItemChanged(m_fullScreenItem);
    }
    if (selectedIndexesDiff) {
        emit selectedIndexesChanged(m_selectedIndexes);
    }
    if (multiSelectionDiff) {
        emit multiSelectionChanged(m_multiSelection);
    }
    if (mergeAvailableDiff) {
        emit mergeAvailableChanged(m_mergeAvailable);
    }
}

void ViewportLayout::keyPressEvent(QKeyEvent *event)
{
    const auto modifiers = event->modifiers() & ~Qt::KeyboardModifiers(Qt::KeypadModifier);
    const bool extend = modifiers == Qt::ShiftModifier;
    const auto cell = focusedCell();
    const bool canNavigate = m_model && !m_syncPending && !m_fullScreen.index.isValid() && (!modifiers || extend)
        && cell.isValid();
    const bool continuing = canNavigate && extend && m_selection.end.isValid()
        && anchorIndex(cell) == anchorIndex(m_selection.start);
    const auto cursor = continuing ? QModelIndex(m_selection.end) : cell;
    const auto step = canNavigate
        ? adjacentCell(event->key(), {cursor.column(), cursor.row()}, m_viewports.rect(cursor)) : std::nullopt;
    if (!step) {
        QQuickItem::keyPressEvent(event);
        return;
    }

    const auto next = m_model->index(step->y(), step->x());
    auto *delegate = findDelegate(anchorIndex(next));
    const bool canMove = delegate && delegate->isVisible() && delegate->isEnabled();
    if (extend) {
        setSelection(cell, canMove ? next : cursor);
    } else if (canMove) {
        setSelection(next, next);
        delegate->forceActiveFocus();
    }
    event->accept();
}

void ViewportLayout::mousePressEvent(QMouseEvent *event)
{
    const auto cell = cellAtPosition(event->localPos());
    auto *delegate = findDelegate(anchorIndex(cell));
    if (!delegate || !delegate->isVisible() || !delegate->isEnabled()) {
        event->ignore();
        return;
    }

    m_selection.dragging = !m_fullScreen.index.isValid();
    if (m_selection.dragging && (event->modifiers() & Qt::ShiftModifier) && focusedCell().isValid()) {
        setSelection(m_selection.start.isValid() ? QModelIndex(m_selection.start) : focusedCell(), cell);
    } else {
        setSelection(cell, cell);
        delegate->forceActiveFocus();
    }
    event->accept();
}

void ViewportLayout::mouseMoveEvent(QMouseEvent *event)
{
    if (!m_selection.dragging || !(event->buttons() & Qt::LeftButton) || m_fullScreen.index.isValid()) {
        event->ignore();
        return;
    }
    const auto cell = cellAtPosition(event->localPos());
    if (cell.isValid()) {
        setSelection(m_selection.start, cell);
    }
    event->accept();
}

void ViewportLayout::mouseReleaseEvent(QMouseEvent *event)
{
    m_selection.dragging = false;
    event->accept();
}

void ViewportLayout::mouseDoubleClickEvent(QMouseEvent *event)
{
    m_selection.dragging = false;
    const auto index = anchorIndex(cellAtPosition(event->localPos()));
    event->setAccepted(index.isValid() && toggleFullScreen(index));
}

void ViewportLayout::mouseUngrabEvent()
{
    m_selection.dragging = false;
    QQuickItem::mouseUngrabEvent();
}

void ViewportLayout::componentComplete()
{
    QQuickItem::componentComplete();
    watchAncestorPosition();
    scheduleSync();
}

void ViewportLayout::geometryChanged(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChanged(newGeometry, oldGeometry);
    scheduleLayout();
}

void ViewportLayout::itemChange(ItemChange change, const ItemChangeData &data)
{
    QQuickItem::itemChange(change, data);
    switch (change) {
    case ItemParentHasChanged:
        watchAncestorPosition();
        break;
    case ItemSceneChange:
        scheduleLayout();
        if (!data.window) {
            m_fullScreen.cancelTransition();
        }
        watchFocus(data.window);
        break;
    case ItemDevicePixelRatioHasChanged:
        scheduleLayout();
        break;
    case ItemVisibleHasChanged:
        if (data.boolValue) {
            updateFocusSelection();
        } else {
            m_selection.dragging = false;
            m_fullScreen.cancelTransition();
            m_fullScreen.index = QPersistentModelIndex{};
            setSelection({}, {});
            scheduleLayout();
        }
        break;
    default:
        break;
    }
}

void ViewportLayout::watchAncestorPosition()
{
    for (const auto &connection : m_ancestorConnections) {
        disconnect(connection);
    }
    m_ancestorConnections.clear();
    for (auto *item = parentItem(); item; item = item->parentItem()) {
        m_ancestorConnections.push_back(connect(item, &QQuickItem::xChanged, this, &ViewportLayout::scheduleLayout));
        m_ancestorConnections.push_back(connect(item, &QQuickItem::yChanged, this, &ViewportLayout::scheduleLayout));
        m_ancestorConnections.push_back(connect(item, &QQuickItem::parentChanged, this, &ViewportLayout::watchAncestorPosition));
    }
    scheduleLayout();
}

void ViewportLayout::scheduleLayout()
{
    m_layoutPending = true;
    polish();
}

void ViewportLayout::scheduleSync()
{
    m_fullScreen.cancelTransition();
    m_syncPending = true;
    scheduleLayout();
}

void ViewportLayout::updatePolish()
{
    if (!isComponentComplete() || !window()) {
        return;
    }
    if (std::exchange(m_syncPending, false)) {
        syncDelegates();
        if (!m_syncPending && !isNull(m_fullScreen.index)) {
            const auto index = QModelIndex(m_fullScreen.index);
            if (!index.isValid() || fullScreenAnchor(index) != index) {
                exitFullScreen();
            }
        }
        if (!m_syncPending) {
            m_selection.set(*this, m_selection.start, m_selection.end);
            updateFocusSelection();
            refreshState();
        }
    }
    if (!m_syncPending && std::exchange(m_layoutPending, false)) {
        layoutDelegates();
    }
}

void ViewportLayout::updateViewports()
{
    m_viewports.update(m_model);
    scheduleSync();
    // The current viewport stays current in its new shape. If it is covered now, the one that
    // took it over is: the delegate of the covered one is released on the next sync.
    setSelection(m_selection.current, m_selection.current);
    auto *delegate = findDelegate(m_selection.current);
    if (delegate && scopedFocusItem() && scopedFocusItem() != delegate) {
        delegate->setFocus(true);
    }
}

void ViewportLayout::syncDelegates()
{
    const bool reuse = !std::exchange(m_replaceDelegates, false);
    const QSize modelSize = m_model && m_delegate && m_delegate->isReady() ? m_model->size() : QSize(0, 0);
    const int columns = modelSize.width();
    std::vector<Tile> next(columns * modelSize.height());
    if (reuse && !next.empty()) {
        for (auto &tile : m_tiles) {
            if (!tile.item) {
                continue;
            }
            const auto index = QModelIndex(tile.index);
            if (index.isValid() && anchorIndex(index) == index) {
                next[tileOffset(index, columns)] = std::move(tile);
                tile.item.clear();
                tile.data.clear();
            }
        }
    }

    // Visibility handlers of retired items can query or update the surviving delegates.
    m_tiles.swap(next);
    m_tileColumns = columns;
    for (const auto &tile : next) {
        if (tile.item) {
            tile.item->setVisible(false);
            tile.item->setParentItem(nullptr);
            tile.item->deleteLater();
        }
    }

    for (int row = 0; row < modelSize.height(); ++row) {
        for (int column = 0; column < columns; ++column) {
            // Completing a QML delegate may change the model or delegate component.
            if (m_syncPending) {
                return;
            }
            const auto index = m_model->index(row, column);
            if (anchorIndex(index) != index) {
                continue;
            }
            auto &tile = m_tiles[tileOffset(index, columns)];
            if (!tile.item) {
                createDelegate(tile, index);
            } else if (tile.data) {
                tile.data->sync(index);
            }
        }
    }
}

void ViewportLayout::createDelegate(Tile &tile, const QModelIndex &index)
{
    // Completing the delegate may replace m_delegate.
    auto *component = m_delegate;
    auto *baseContext = component->creationContext();
    if (!baseContext) {
        baseContext = qmlContext(this);
    }
    if (!baseContext) {
        baseContext = component->engine()->rootContext();
    }

    auto *delegateContext = new QQmlContext(baseContext, this);
    auto *data = new DelegateData(this, delegateContext, index);

    auto *object = component->beginCreate(delegateContext);
    auto *item = qobject_cast<QQuickItem *>(object);
    if (item) {
        delegateContext->setParent(item);
        tile = Tile{index, item, data};
        item->setParent(this);
        item->setParentItem(this);
    }
    component->completeCreate();
    if (!item) {
        if (object) {
            qmlWarning(this) << "ViewportLayout delegate must be a Qt Quick Item";
            delete object;
        }
        delete delegateContext;
    }
}

void ViewportLayout::layoutDelegates()
{
    const bool hasDelegates = std::any_of(m_tiles.cbegin(), m_tiles.cend(), [](const Tile &tile) {
        return !tile.item.isNull();
    });
    if (!hasDelegates || !m_model || m_model->size().isEmpty() || !(width() > 0 && height() > 0)) {
        m_fullScreen.cancelTransition();
        m_geometry.clear();
        for (const auto &tile : m_tiles) {
            if (tile.item) {
                tile.item->setSize({0, 0});
            }
        }
        return;
    }

    const QSize modelSize = m_model->size();
    m_geometry.update(modelSize, m_aspectRatio, QRectF(mapToScene(QPointF()), size()),
                      window()->effectiveDevicePixelRatio());
    for (const auto &tile : m_tiles) {
        if (!tile.item) {
            continue;
        }
        const bool expanded = m_fullScreen.index.isValid() && tile.index == m_fullScreen.index;
        const QRectF geometry = expanded ? boundingRect() : m_geometry.rect(m_viewports.rect(tile.index));
        if (!m_fullScreen.animate(tile, geometry)) {
            setDelegateGeometry(tile.item, geometry);
            tile.item->setZ(expanded ? 1 : 0);
        }
    }
}
