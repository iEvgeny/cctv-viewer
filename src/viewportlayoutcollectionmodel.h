#ifndef VIEWPORTLAYOUTCOLLECTIONMODEL_H
#define VIEWPORTLAYOUTCOLLECTIONMODEL_H

#include <vector>

#include <QAbstractListModel>
#include <QQmlListProperty>

#include "viewportlayoutmodel.h"

class ViewportLayoutCollectionModel : public QAbstractListModel
{
    Q_OBJECT

    Q_PROPERTY(int count READ count NOTIFY countChanged)
    Q_PROPERTY(QQmlListProperty<ViewportLayoutModel> models READ models)
    Q_CLASSINFO("DefaultProperty", "models")

public:
    enum ModelRoles {
        LayoutModel = Qt::UserRole + 1
    };

    explicit ViewportLayoutCollectionModel(QObject *parent = nullptr);

    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;
    int rowCount(const QModelIndex &parent = {}) const override;

    int count() const;
    Q_INVOKABLE ViewportLayoutModel *get(int index) const;
    Q_INVOKABLE ViewportLayoutModel *append();
    Q_INVOKABLE void remove(int index);

    Q_INVOKABLE void fromJSValue(const QVariantList &models);
    Q_INVOKABLE QVariantList toJSValue() const;

    QQmlListProperty<ViewportLayoutModel> models();

signals:
    void changed();
    void countChanged(int count);

private:
    void appendModel(ViewportLayoutModel *model);
    void watchModel(ViewportLayoutModel *model);
    void disposeModel(ViewportLayoutModel *model);

    std::vector<ViewportLayoutModel *> m_models;
};

#endif // VIEWPORTLAYOUTCOLLECTIONMODEL_H
