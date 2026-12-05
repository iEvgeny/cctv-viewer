#include "viewportlayoutmodel.h"

#include <cmath>
#include <algorithm>

#include <QMetaClassInfo>
#include <QMetaMethod>
#include <QMetaProperty>
#include <QScopedValueRollback>
#include <QUrl>

namespace {

QSize readSize(const QVariant &value)
{
    if (value.userType() == QMetaType::QSize) {
        return value.toSize();
    }
    const auto map = value.toMap();
    return {map.value(QStringLiteral("width")).toInt(), map.value(QStringLiteral("height")).toInt()};
}

QVariantMap saveSize(QSize size)
{
    return {{QStringLiteral("width"), size.width()}, {QStringLiteral("height"), size.height()}};
}

bool isGeometry(const QMetaProperty &property)
{
    const QMetaObject &meta = ViewportLayoutItem::staticMetaObject;
    const QMetaClassInfo group = meta.classInfo(meta.indexOfClassInfo(property.name()));
    return qstrcmp(group.value(), "geometry") == 0;
}

} // namespace

ViewportLayoutItem::ViewportLayoutItem(QObject *parent)
    : QObject(parent)
{
    const QMetaMethod geometry = QMetaMethod::fromSignal(&ViewportLayoutItem::geometryChanged);
    const QMetaMethod data = QMetaMethod::fromSignal(&ViewportLayoutItem::dataChanged);
    for (int i = staticMetaObject.propertyOffset(); i < staticMetaObject.propertyCount(); ++i) {
        const QMetaProperty property = staticMetaObject.property(i);
        connect(this, property.notifySignal(), this, isGeometry(property) ? geometry : data);
    }
}

void ViewportLayoutItem::setVolume(double volume)
{
    // qFuzzyCompare() cannot compare with zero, a regular volume here; adding 1.0 is Qt's own remedy
    if (qFuzzyCompare(1.0 + m_volume, 1.0 + volume)) {
        return;
    }
    m_volume = volume;
    emit volumeChanged(m_volume);
}

void ViewportLayoutItem::clear()
{
    const ViewportLayoutItem defaults;
    for (int i = staticMetaObject.propertyOffset(); i < staticMetaObject.propertyCount(); ++i) {
        const QMetaProperty property = staticMetaObject.property(i);
        if (!isGeometry(property)) {
            property.write(this, property.read(&defaults));
        }
    }
}

QVariantMap ViewportLayoutItem::splitCredentials(const QString &url) const
{
    QVariantMap result{
        {QStringLiteral("url"), url},
        {QStringLiteral("username"), QString()},
        {QStringLiteral("password"), QString()},
        {QStringLiteral("found"), false}
    };

    const QUrl parsed(url);
    if (!parsed.isValid() || parsed.scheme().isEmpty() || parsed.host().isEmpty()) {
        return result;
    }

    const QString username = parsed.userName();
    const QString password = parsed.password();
    if (username.isEmpty() && password.isEmpty()) {
        return result;
    }

    QUrl sanitized(parsed);
    sanitized.setUserName(QString());
    sanitized.setPassword(QString());

    result.insert(QStringLiteral("url"), sanitized.toString(QUrl::FullyEncoded));
    result.insert(QStringLiteral("username"), username);
    result.insert(QStringLiteral("password"), password);
    result.insert(QStringLiteral("found"), true);
    return result;
}

QString ViewportLayoutItem::connectionUrl(const QString &url) const
{
    const QUrl parsed(url);
    if (!parsed.isValid() || parsed.scheme().isEmpty() || parsed.host().isEmpty()) {
        return url;
    }

    // A URL with its own credentials keeps working as before.
    if (!parsed.userName().isEmpty() || !parsed.password().isEmpty()) {
        return url;
    }

    if (m_username.isEmpty()) {
        return url;
    }

    QUrl withCredentials(parsed);
    withCredentials.setUserName(m_username);
    withCredentials.setPassword(m_password);
    return withCredentials.toString(QUrl::FullyEncoded);
}

ViewportLayoutModel::ViewportLayoutModel(QObject *parent)
    : QAbstractTableModel(parent)
{
    connect(this, &ViewportLayoutModel::sizeChanged, this, &ViewportLayoutModel::changed);
    connect(this, &ViewportLayoutModel::aspectRatioChanged, this, &ViewportLayoutModel::changed);
    connect(this, &ViewportLayoutModel::spansChanged, this, &ViewportLayoutModel::changed);
}

ViewportLayoutItem *ViewportLayoutModel::createItem()
{
    auto *item = new ViewportLayoutItem(this);
    QQmlEngine::setObjectOwnership(item, QQmlEngine::CppOwnership);
    connect(item, &ViewportLayoutItem::geometryChanged, this, [this] {
        if (!m_itemsEchoGuard) {
            commitSpans();
        }
    });
    connect(item, &ViewportLayoutItem::dataChanged, this, [this] {
        if (!m_itemsEchoGuard) {
            emit changed();
        }
    });
    return item;
}

void ViewportLayoutModel::releaseItem(ViewportLayoutItem *item)
{
    if (!item) {
        return;
    }
    item->disconnect(this);
    item->deleteLater();
}

void ViewportLayoutModel::ensureGridSize(int rows, int columns)
{
    if (static_cast<int>(m_grid.size()) < rows) {
        m_grid.resize(rows);
    }
    for (int r = 0; r < rows; ++r) {
        auto &row = m_grid[r];
        if (static_cast<int>(row.size()) < columns) {
            const int oldCols = static_cast<int>(row.size());
            row.resize(columns, nullptr);
            for (int c = oldCols; c < columns; ++c) {
                row[c] = createItem();
            }
        }
    }
}

int ViewportLayoutModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_size.height();
}

int ViewportLayoutModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_size.width();
}

bool ViewportLayoutModel::contains(const QModelIndex &index) const
{
    return index.isValid() && index.model() == this
        && index.row() < m_size.height() && index.column() < m_size.width();
}

int ViewportLayoutModel::flatIndex(const QModelIndex &index) const
{
    return contains(index) ? index.row() * m_size.width() + index.column() : -1;
}

QModelIndex ViewportLayoutModel::modelIndex(int flat) const
{
    if (m_size.width() <= 0 || flat < 0 || flat >= m_size.width() * m_size.height()) {
        return {};
    }
    return index(flat / m_size.width(), flat % m_size.width());
}

ViewportLayoutItem *ViewportLayoutModel::get(int index) const
{
    return get(modelIndex(index));
}

ViewportLayoutItem *ViewportLayoutModel::get(const QModelIndex &index) const
{
    return contains(index) ? m_grid[index.row()][index.column()] : nullptr;
}

QVariant ViewportLayoutModel::data(const QModelIndex &index, int role) const
{
    return role == LayoutItem ? QVariant::fromValue(get(index)) : QVariant();
}

QHash<int, QByteArray> ViewportLayoutModel::roleNames() const
{
    return {{LayoutItem, "layoutItem"}};
}

QSize ViewportLayoutModel::span(const QModelIndex &index) const
{
    const auto *item = get(index);
    return item ? QSize(item->columnSpan(), item->rowSpan()) : QAbstractTableModel::span(index);
}

void ViewportLayoutModel::setSize(QSize size)
{
    resize(size);
}

void ViewportLayoutModel::setSpan(ViewportLayoutItem *item, QSize span)
{
    const QScopedValueRollback<bool> rollback(m_itemsEchoGuard, true);
    item->setColumnSpan(span.width());
    item->setRowSpan(span.height());
}

bool ViewportLayoutModel::normalizeSpans(QSize size)
{
    const QRect bounds(QPoint(), size);
    std::vector<QRect> merges;
    bool changed = false;
    for (int row = 0; row < static_cast<int>(m_grid.size()); ++row) {
        for (int column = 0; column < static_cast<int>(m_grid[row].size()); ++column) {
            auto *item = m_grid[row][column];
            const QRect cells(column, row, item->columnSpan(), item->rowSpan());
            if (cells.size() == QSize(1, 1)) {
                continue;
            }
            const bool collides = std::any_of(merges.cbegin(), merges.cend(), [&cells](const QRect &earlier) {
                return earlier.intersects(cells);
            });
            if (cells.isValid() && bounds.contains(cells) && !collides) {
                merges.push_back(cells);
            } else {
                setSpan(item, {1, 1});
                changed = true;
            }
        }
    }
    return changed;
}

void ViewportLayoutModel::commitSpans()
{
    normalizeSpans(m_size);
    emit spansChanged();
}

bool ViewportLayoutModel::isMerged(const QRect &cells) const
{
    return cells.size() != QSize(1, 1) && span(index(cells.top(), cells.left())) == cells.size();
}

bool ViewportLayoutModel::canMerge(const QRect &cells) const
{
    if (!cells.isValid() || cells.size() == QSize(1, 1) || !QRect(QPoint(), m_size).contains(cells)) {
        return false;
    }
    // A merged viewport is either all inside the cells or all outside
    for (int row = 0; row < m_size.height(); ++row) {
        for (int column = 0; column < m_size.width(); ++column) {
            const QRect other(QPoint(column, row), span(index(row, column)));
            const bool merged = other.size() != QSize(1, 1);
            if (merged && cells.intersects(other) && (cells == other || !cells.contains(other))) {
                return false;
            }
        }
    }
    return true;
}

bool ViewportLayoutModel::merge(const QRect &cells)
{
    if (!canMerge(cells)) {
        return false;
    }
    // The viewports inside the cells are covered now, and normalizing unmerges them
    setSpan(m_grid[cells.top()][cells.left()], cells.size());
    commitSpans();
    return true;
}

bool ViewportLayoutModel::unmerge(const QModelIndex &index)
{
    if (span(index) == QSize(1, 1)) {
        return false;
    }
    setSpan(get(index), {1, 1});
    commitSpans();
    return true;
}

bool ViewportLayoutModel::canToggleMerge(const QRect &cells) const
{
    return isMerged(cells) || canMerge(cells);
}

bool ViewportLayoutModel::toggleMerge(const QRect &cells)
{
    return isMerged(cells) ? unmerge(index(cells.top(), cells.left())) : merge(cells);
}

bool ViewportLayoutModel::resize(QSize size, CropPolicy policy)
{
    if (!size.isValid()) {
        return false;
    }
    if (size == m_size) {
        if (policy == CropPolicy::Discard) {
            for (int r = size.height(); r < static_cast<int>(m_grid.size()); ++r) {
                for (auto *item : m_grid[r]) {
                    releaseItem(item);
                }
            }
            if (static_cast<int>(m_grid.size()) > size.height()) {
                m_grid.resize(size.height());
            }
            for (auto &row : m_grid) {
                for (int c = size.width(); c < static_cast<int>(row.size()); ++c) {
                    releaseItem(row[c]);
                }
                if (static_cast<int>(row.size()) > size.width()) {
                    row.resize(size.width());
                }
            }
        }
        return true;
    }

    // A merge that does not fit the new size is unmerged for good, while its cells are still there
    if (normalizeSpans(size)) {
        emit spansChanged();
    }

    if (size.height() < m_size.height()) {
        resizeRows(size.height(), policy);
    }
    if (size.width() != m_size.width()) {
        resizeColumns(size.width(), policy);
    }
    if (size.height() > m_size.height()) {
        resizeRows(size.height(), policy);
    }

    emit sizeChanged(m_size);
    return true;
}

void ViewportLayoutModel::resizeRows(int rows, CropPolicy policy)
{
    const int oldRows = m_size.height();
    if (rows < oldRows) {
        beginRemoveRows({}, rows, oldRows - 1);
        if (policy == CropPolicy::Discard) {
            for (int r = rows; r < static_cast<int>(m_grid.size()); ++r) {
                for (auto *item : m_grid[r]) {
                    releaseItem(item);
                }
            }
            m_grid.resize(rows);
        }
        m_size.setHeight(rows);
        endRemoveRows();
    } else {
        beginInsertRows({}, oldRows, rows - 1);
        ensureGridSize(rows, m_size.width());
        m_size.setHeight(rows);
        endInsertRows();
    }
}

void ViewportLayoutModel::resizeColumns(int columns, CropPolicy policy)
{
    const int oldColumns = m_size.width();
    if (columns < oldColumns) {
        beginRemoveColumns({}, columns, oldColumns - 1);
        if (policy == CropPolicy::Discard) {
            for (auto &row : m_grid) {
                for (int c = columns; c < static_cast<int>(row.size()); ++c) {
                    releaseItem(row[c]);
                }
                if (static_cast<int>(row.size()) > columns) {
                    row.resize(columns);
                }
            }
        }
        m_size.setWidth(columns);
        endRemoveColumns();
    } else {
        beginInsertColumns({}, oldColumns, columns - 1);
        ensureGridSize(m_size.height(), columns);
        m_size.setWidth(columns);
        endInsertColumns();
    }
}

void ViewportLayoutModel::fromJSValue(const QVariantMap &layout)
{
    const QSize ratio = readSize(layout.value(QStringLiteral("aspectRatio")));
    if (!ratio.isEmpty()) {
        setAspectRatio(ratio);
    }

    const QVariantList items = layout.value(QStringLiteral("items")).toList();
    QSize size = readSize(layout.value(QStringLiteral("size")));
    if (size.isEmpty()) {
        const int side = std::max(1, static_cast<int>(std::ceil(std::sqrt(items.size()))));
        size = {side, side};
    }

    // Reset existing items cleanly when loading a preset
    resize({0, 0}, CropPolicy::Discard);
    if (!resize(size, CropPolicy::Discard)) {
        return;
    }
    const int count = std::min(static_cast<int>(items.size()), m_size.width() * m_size.height());

    {
        const QScopedValueRollback<bool> rollback(m_itemsEchoGuard, true);
        const QMetaObject &meta = ViewportLayoutItem::staticMetaObject;
        for (int i = 0; i < count; ++i) {
            const QVariantMap savedItem = items.at(i).toMap();
            for (int p = meta.propertyOffset(); p < meta.propertyCount(); ++p) {
                const QMetaProperty property = meta.property(p);
                const QString key = QString::fromLatin1(property.name());
                if (savedItem.contains(key)) {
                    property.write(get(i), savedItem.value(key));
                }
            }
        }
    }

    normalizeSpans(m_size);
    emit spansChanged();
}

QVariantMap ViewportLayoutModel::toJSValue() const
{
    const QMetaObject &meta = ViewportLayoutItem::staticMetaObject;
    QVariantList items;
    const int width = m_size.width();
    const int height = m_size.height();
    items.reserve(width * height);

    for (int r = 0; r < height; ++r) {
        for (int c = 0; c < width; ++c) {
            const auto *item = m_grid[r][c];
            QVariantMap savedItem;
            for (int p = meta.propertyOffset(); p < meta.propertyCount(); ++p) {
                const QMetaProperty property = meta.property(p);
                savedItem.insert(QString::fromLatin1(property.name()), property.read(item));
            }
            items.append(savedItem);
        }
    }

    return {
        {QStringLiteral("size"), saveSize(m_size)},
        {QStringLiteral("aspectRatio"), saveSize(m_aspectRatio)},
        {QStringLiteral("items"), items}
    };
}
