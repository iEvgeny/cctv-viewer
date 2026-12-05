#ifndef VIEWPORTLAYOUTMODEL_H
#define VIEWPORTLAYOUTMODEL_H

#include <vector>

#include <QRect>
#include <QAbstractTableModel>
#include <QQmlEngine>

#include "qmlavpropertyhelpers.h"

class ViewportLayoutItem : public QObject
{
    Q_OBJECT

    QMLAV_PROPERTY(QString, url, setUrl, urlChanged);
    QMLAV_PROPERTY(QString, username, setUsername, usernameChanged);
    QMLAV_PROPERTY(QString, password, setPassword, passwordChanged);
    QMLAV_PROPERTY(int, columnSpan, setColumnSpan, columnSpanChanged) = 1;
    QMLAV_PROPERTY(int, rowSpan, setRowSpan, rowSpanChanged) = 1;
    QMLAV_PROPERTY_DECL(double, volume, setVolume, volumeChanged) = 0.0;
    QMLAV_PROPERTY(QVariantMap, avFormatOptions, setAVFormatOptions, avFormatOptionsChanged);

    Q_CLASSINFO("columnSpan", "geometry")
    Q_CLASSINFO("rowSpan", "geometry")

public:
    explicit ViewportLayoutItem(QObject *parent = nullptr);

    Q_INVOKABLE void clear();
    Q_INVOKABLE QVariantMap splitCredentials(const QString &url) const;
    Q_INVOKABLE QString connectionUrl(const QString &url) const;

signals:
    void geometryChanged();
    void dataChanged();
};
QML_DECLARE_TYPE(ViewportLayoutItem)

class ViewportLayoutModel : public QAbstractTableModel
{
    Q_OBJECT

    QMLAV_PROPERTY_DECL(QSize, size, setSize, sizeChanged) = {0, 0};
    QMLAV_PROPERTY(QSize, aspectRatio, setAspectRatio, aspectRatioChanged) = {16, 9};

public:
    enum class CropPolicy { Discard, Keep };
    Q_ENUM(CropPolicy)

    enum ModelRoles {
        LayoutItem = Qt::UserRole + 1
    };

    explicit ViewportLayoutModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    QSize span(const QModelIndex &index) const override;

    Q_INVOKABLE ViewportLayoutItem *get(int index) const;
    Q_INVOKABLE bool resize(QSize size, CropPolicy policy = CropPolicy::Keep);

    void fromJSValue(const QVariantMap &layout);
    QVariantMap toJSValue() const;

    int flatIndex(const QModelIndex &index) const;
    QModelIndex modelIndex(int index) const;
    ViewportLayoutItem *get(const QModelIndex &index) const;

    bool canMerge(const QRect &cells) const;
    bool merge(const QRect &cells);
    bool unmerge(const QModelIndex &index);
    bool canToggleMerge(const QRect &cells) const;
    bool toggleMerge(const QRect &cells);

signals:
    void spansChanged();
    void changed();

private:
    ViewportLayoutItem *createItem();
    void releaseItem(ViewportLayoutItem *item);
    void ensureGridSize(int rows, int columns);

    bool contains(const QModelIndex &index) const;
    bool isMerged(const QRect &cells) const;
    void setSpan(ViewportLayoutItem *item, QSize span);
    bool normalizeSpans(QSize size);
    void commitSpans();

    void resizeRows(int rows, CropPolicy policy);
    void resizeColumns(int columns, CropPolicy policy);

    using Row = std::vector<ViewportLayoutItem *>;

    std::vector<Row> m_grid;
    bool m_itemsEchoGuard = false;
};

#endif // VIEWPORTLAYOUTMODEL_H
