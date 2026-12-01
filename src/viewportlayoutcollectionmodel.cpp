#include "viewportlayoutcollectionmodel.h"

namespace {

// TODO: Declare in the class and use in Q_PROPERTY after the Qt 6 port. Qt 5 resolves the property
// type by the name moc has written down, and does not see a list property behind an alias.
using LayoutList = QQmlListProperty<ViewportLayoutModel>;

} // namespace

ViewportLayoutCollectionModel::ViewportLayoutCollectionModel(QObject *parent)
    : QAbstractListModel(parent)
{
    const auto announce = [this] {
        emit countChanged(count());
        emit changed();
    };
    connect(this, &QAbstractItemModel::rowsInserted, this, announce);
    connect(this, &QAbstractItemModel::rowsRemoved, this, announce);
    connect(this, &QAbstractItemModel::modelReset, this, announce);
}

QVariant ViewportLayoutCollectionModel::data(const QModelIndex &index, int role) const
{
    if (role != LayoutModel || index.model() != this || !hasIndex(index.row(), index.column())) {
        return {};
    }
    return QVariant::fromValue(get(index.row()));
}

QHash<int, QByteArray> ViewportLayoutCollectionModel::roleNames() const
{
    return {{LayoutModel, "layoutModel"}};
}

int ViewportLayoutCollectionModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : count();
}

int ViewportLayoutCollectionModel::count() const
{
    return static_cast<int>(m_models.size());
}

ViewportLayoutModel *ViewportLayoutCollectionModel::get(int index) const
{
    return index >= 0 && index < count() ? m_models[index] : nullptr;
}

ViewportLayoutModel *ViewportLayoutCollectionModel::append()
{
    auto *model = new ViewportLayoutModel(this);
    appendModel(model);
    return model;
}

void ViewportLayoutCollectionModel::appendModel(ViewportLayoutModel *model)
{
    model->setParent(this);

    const int row = count();
    beginInsertRows({}, row, row);
    m_models.push_back(model);
    watchModel(model);
    endInsertRows();
}

void ViewportLayoutCollectionModel::remove(int index)
{
    auto *model = get(index);
    if (!model) {
        return;
    }

    beginRemoveRows({}, index, index);
    m_models.erase(m_models.begin() + index);
    disposeModel(model);
    endRemoveRows();
}

void ViewportLayoutCollectionModel::fromJSValue(const QVariantList &models)
{
    std::vector<ViewportLayoutModel *> restored;
    restored.reserve(models.size());
    for (const auto &value : models) {
        auto *model = new ViewportLayoutModel(this);
        model->fromJSValue(value.toMap());
        watchModel(model);
        restored.push_back(model);
    }

    beginResetModel();
    m_models.swap(restored);
    for (auto *model : restored) {
        disposeModel(model);
    }
    endResetModel();
}

QVariantList ViewportLayoutCollectionModel::toJSValue() const
{
    QVariantList saved;
    saved.reserve(count());
    for (const auto *model : m_models) {
        saved.append(model->toJSValue());
    }
    return saved;
}

LayoutList ViewportLayoutCollectionModel::models()
{
    // The default list supports declarative appends; collection methods handle removal and replacement.
    return LayoutList{
        this, nullptr,
        [](LayoutList *list, ViewportLayoutModel *model) {
            static_cast<ViewportLayoutCollectionModel *>(list->object)->appendModel(model);
        },
        [](LayoutList *list) {
            return static_cast<ViewportLayoutCollectionModel *>(list->object)->count();
        },
        [](LayoutList *list, int index) {
            return static_cast<ViewportLayoutCollectionModel *>(list->object)->get(index);
        },
        nullptr
    };
}

void ViewportLayoutCollectionModel::watchModel(ViewportLayoutModel *model)
{
    connect(model, &ViewportLayoutModel::changed, this, &ViewportLayoutCollectionModel::changed);
}

void ViewportLayoutCollectionModel::disposeModel(ViewportLayoutModel *model)
{
    model->disconnect(this);
    model->deleteLater();
}
