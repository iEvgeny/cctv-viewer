#include "viewportlayoutmodel.h"
#include "viewportlayoutcollectionmodel.h"

#include <memory>

#include <QAbstractItemModelTester>
#include <QSignalSpy>
#include <QTest>
#include <QQmlEngine>
#include <QQmlComponent>
#include <QUrl>

class TestViewportLayoutModel : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void sizeAndAspectRatioReportChanged();
    void resizeUsesTableNotifications();
    void keepRestoresViewportData();
    void credentialsRoundTrip();
    void splitsCredentialsFromUrl();
    void composesConnectionUrl();
    void discardClearsCroppedCells();
    void discardDropsPreviouslyRetainedCells();
    void resizeTakesPolicyFromQml();
    void itemIsTheOnlyRole();
    void editingAnItemNotifiesTheModel();
    void spansWrittenToItemsAreNormalized();
    void earlierMergeWinsCollision();
    void mergeAndUnmergeKeepViewportData();
    void rejectsInvalidMerges();
    void mergeAbsorbsFullyContainedBlocks();
    void toggleMergeUnmergesExactViewport();
    void sanitizesHandEditedPresetJson();
    void presetWithoutSizeFitsItemsIntoSquare_data();
    void presetWithoutSizeFitsItemsIntoSquare();
    void collectionReportsChanged();
    void collectionRestoresRectangularMerges();
    void collectionRestoresLargeLayout();
    void clippedMergeIsUnmergedForGood_data();
    void clippedMergeIsUnmergedForGood();
};

void TestViewportLayoutModel::initTestCase()
{
    // MOC spells the signal arguments of QMLAV_PROPERTY as QmlAVPropertyType<T>, a name QSignalSpy
    // cannot resolve on its own.
    qRegisterMetaType<QSize>("QmlAVPropertyType<QSize>");

    qmlRegisterType<ViewportLayoutItem>("CCTV_Viewer.Models", 1, 0, "ViewportLayoutItem");
    qmlRegisterType<ViewportLayoutModel>("CCTV_Viewer.Models", 1, 0, "ViewportLayoutModel");
    qmlRegisterType<ViewportLayoutCollectionModel>("CCTV_Viewer.Models", 1, 0, "ViewportLayoutCollectionModel");
}

void TestViewportLayoutModel::sizeAndAspectRatioReportChanged()
{
    ViewportLayoutModel model;
    QSignalSpy modelChanges(&model, &ViewportLayoutModel::changed);

    QVERIFY(model.resize({2, 2}));
    QCOMPARE(modelChanges.size(), 1);
    model.setAspectRatio({4, 3});
    QCOMPARE(model.aspectRatio(), QSize(4, 3));
    QCOMPARE(modelChanges.size(), 2);
    model.setAspectRatio({4, 3});
    QCOMPARE(modelChanges.size(), 2);
}

void TestViewportLayoutModel::resizeUsesTableNotifications()
{
    ViewportLayoutModel model;
    QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
    QSignalSpy sizes(&model, &ViewportLayoutModel::sizeChanged);
    QSignalSpy rows(&model, &QAbstractItemModel::rowsInserted);
    QSignalSpy columns(&model, &QAbstractItemModel::columnsRemoved);
    QSignalSpy resets(&model, &QAbstractItemModel::modelReset);

    QCOMPARE(model.size(), QSize(0, 0));
    QVERIFY(model.resize({4, 2}));
    QCOMPARE(model.size(), QSize(4, 2));
    QCOMPARE(rows.size(), 1);
    QCOMPARE(sizes.size(), 1);
    QCOMPARE(sizes.at(0).at(0).toSize(), QSize(4, 2));

    const QPersistentModelIndex kept(model.index(1, 0));
    const QPersistentModelIndex cropped(model.index(1, 3));
    model.get(kept)->setUrl(QStringLiteral("kept"));
    QVERIFY(model.resize({2, 3}));
    QVERIFY(kept.isValid());
    QCOMPARE(kept, QPersistentModelIndex(model.index(1, 0)));
    QCOMPARE(model.get(kept)->url(), QStringLiteral("kept"));
    QVERIFY(!cropped.isValid());
    QCOMPARE(rows.size(), 2);
    QCOMPARE(columns.size(), 1);
    QCOMPARE(sizes.size(), 2);
    QCOMPARE(resets.size(), 0);

    QVERIFY(model.resize({2, 3}));
    QVERIFY(!model.resize({-1, 3}));
    QCOMPARE(model.size(), QSize(2, 3));
    QCOMPARE(sizes.size(), 2);
}

void TestViewportLayoutModel::keepRestoresViewportData()
{
    ViewportLayoutModel model;
    QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
    QVERIFY(model.resize({4, 3}));
    auto *item = model.get(model.index(2, 3));
    QVERIFY(item);
    const QVariantMap options{{QStringLiteral("rtsp_transport"), QStringLiteral("tcp")}};
    item->setUrl(QStringLiteral("stream"));
    item->setVolume(0.5);
    item->setAVFormatOptions(options);

    QVERIFY(model.resize({2, 2}));
    QVERIFY(!model.index(2, 3).isValid());
    QCOMPARE(model.get(model.index(2, 3)), nullptr);
    QVERIFY(model.resize({2, 4}));
    QVERIFY(!model.index(2, 3).isValid());
    QVERIFY(model.resize({5, 4}));
    const auto *restored = model.get(model.index(2, 3));
    QVERIFY(restored);
    QCOMPARE(restored->url(), QStringLiteral("stream"));
    QCOMPARE(restored->volume(), 0.5);
    QCOMPARE(restored->avFormatOptions(), options);
    QVERIFY(model.get(model.index(3, 4))->url().isEmpty());
}

void TestViewportLayoutModel::credentialsRoundTrip()
{
    ViewportLayoutModel model;
    QVERIFY(model.resize({1, 1}));
    auto *item = model.get(0);
    QVERIFY(item);
    QCOMPARE(item->username(), QString());
    QCOMPARE(item->password(), QString());

    item->setUsername(QStringLiteral("viewer"));
    item->setPassword(QStringLiteral("p@ss:word"));

    const QVariantMap saved = model.toJSValue();
    const QVariantMap savedItem = saved.value(QStringLiteral("items")).toList().first().toMap();
    QCOMPARE(savedItem.value(QStringLiteral("username")).toString(), QStringLiteral("viewer"));
    QCOMPARE(savedItem.value(QStringLiteral("password")).toString(), QStringLiteral("p@ss:word"));

    ViewportLayoutModel restored;
    restored.fromJSValue(saved);
    QCOMPARE(restored.get(0)->username(), QStringLiteral("viewer"));
    QCOMPARE(restored.get(0)->password(), QStringLiteral("p@ss:word"));

    restored.get(0)->clear();
    QCOMPARE(restored.get(0)->username(), QString());
    QCOMPARE(restored.get(0)->password(), QString());
}

void TestViewportLayoutModel::splitsCredentialsFromUrl()
{
    ViewportLayoutModel model;
    QVERIFY(model.resize({1, 1}));
    auto *item = model.get(0);

    const QVariantMap info = item->splitCredentials(
        QStringLiteral("rtsp://viewer:p%40ss%3Aword@camera.local:554/live?profile=1"));
    QCOMPARE(info.value(QStringLiteral("found")).toBool(), true);
    QCOMPARE(info.value(QStringLiteral("username")).toString(), QStringLiteral("viewer"));
    QCOMPARE(info.value(QStringLiteral("password")).toString(), QStringLiteral("p@ss:word"));
    QCOMPARE(info.value(QStringLiteral("url")).toString(),
             QStringLiteral("rtsp://camera.local:554/live?profile=1"));

    const QVariantMap plain = item->splitCredentials(QStringLiteral("rtsp://camera.local/live"));
    QCOMPARE(plain.value(QStringLiteral("found")).toBool(), false);
    QCOMPARE(plain.value(QStringLiteral("url")).toString(), QStringLiteral("rtsp://camera.local/live"));

    const QVariantMap localFile = item->splitCredentials(QStringLiteral("/tmp/live.ts"));
    QCOMPARE(localFile.value(QStringLiteral("found")).toBool(), false);
}

void TestViewportLayoutModel::composesConnectionUrl()
{
    ViewportLayoutModel model;
    QVERIFY(model.resize({1, 1}));
    auto *item = model.get(0);
    item->setUsername(QStringLiteral("viewer"));
    item->setPassword(QStringLiteral("p@ss:word"));

    const QUrl composed(item->connectionUrl(QStringLiteral("rtsp://camera.local:554/live?x=1")));
    QCOMPARE(composed.userName(), QStringLiteral("viewer"));
    QCOMPARE(composed.password(), QStringLiteral("p@ss:word"));
    QCOMPARE(composed.host(), QStringLiteral("camera.local"));
    QCOMPARE(composed.port(), 554);
    QCOMPARE(composed.query(), QStringLiteral("x=1"));

    const QString embedded = QStringLiteral("rtsp://other:secret@camera.local/live");
    QCOMPARE(item->connectionUrl(embedded), embedded);

    item->setUsername(QString());
    QCOMPARE(item->connectionUrl(QStringLiteral("rtsp://camera.local/live")),
             QStringLiteral("rtsp://camera.local/live"));
}

void TestViewportLayoutModel::discardClearsCroppedCells()
{
    ViewportLayoutModel model;
    QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
    QVERIFY(model.resize({3, 2}));
    model.get(model.index(0, 1))->setUrl(QStringLiteral("kept"));
    model.get(model.index(0, 2))->setUrl(QStringLiteral("column"));
    model.get(model.index(1, 1))->setUrl(QStringLiteral("row"));
    QVERIFY(model.resize({2, 1}, ViewportLayoutModel::CropPolicy::Discard));
    QVERIFY(model.resize({3, 2}));
    QCOMPARE(model.get(model.index(0, 1))->url(), QStringLiteral("kept"));
    QVERIFY(model.get(model.index(0, 2))->url().isEmpty());
    QVERIFY(model.get(model.index(1, 1))->url().isEmpty());
}

void TestViewportLayoutModel::discardDropsPreviouslyRetainedCells()
{
    const auto discard = ViewportLayoutModel::CropPolicy::Discard;
    ViewportLayoutModel model;
    QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
    const auto url = [&model](int row, int column) {
        return model.get(model.index(row, column))->url();
    };
    QVERIFY(model.resize({3, 3}));
    model.get(model.index(0, 2))->setUrl(QStringLiteral("column"));
    model.get(model.index(2, 0))->setUrl(QStringLiteral("row"));
    model.get(model.index(2, 2))->setUrl(QStringLiteral("corner"));
    QVERIFY(model.resize({2, 2}));

    QVERIFY(model.resize({1, 2}, discard));
    QVERIFY(model.resize({3, 3}));
    QVERIFY(url(0, 2).isEmpty());
    QVERIFY(url(2, 2).isEmpty());
    QCOMPARE(url(2, 0), QStringLiteral("row"));

    model.get(model.index(0, 2))->setUrl(QStringLiteral("column"));
    QVERIFY(model.resize({2, 3}));
    QVERIFY(model.resize({2, 2}, discard));
    QVERIFY(model.resize({3, 3}));
    QVERIFY(url(2, 0).isEmpty());
    QCOMPARE(url(0, 2), QStringLiteral("column"));
}

void TestViewportLayoutModel::resizeTakesPolicyFromQml()
{
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData(R"(
        import CCTV_Viewer.Models 1.0

        ViewportLayoutModel {
            function shrink(keep) {
                return resize(Qt.size(1, 1), keep ? ViewportLayoutModel.Keep : ViewportLayoutModel.Discard);
            }
            function writeCell(index, url) {
                get(index).url = url;
            }
        }
    )", QUrl());
    std::unique_ptr<QObject> root(component.create());
    QVERIFY2(root, qPrintable(component.errorString()));
    auto &model = *qobject_cast<ViewportLayoutModel *>(root.get());

    for (const bool keep : {true, false}) {
        QVERIFY(model.resize({2, 2}));
        QVERIFY(QMetaObject::invokeMethod(&model, "writeCell", Q_ARG(QVariant, 3), Q_ARG(QVariant, QStringLiteral("cropped"))));
        QVariant resized;
        QVERIFY(QMetaObject::invokeMethod(&model, "shrink", Q_RETURN_ARG(QVariant, resized), Q_ARG(QVariant, keep)));
        QVERIFY(resized.toBool());
        QCOMPARE(model.size(), QSize(1, 1));
        QVERIFY(model.resize({2, 2}));
        QCOMPARE(model.get(3)->url(), keep ? QStringLiteral("cropped") : QString());
    }
}

void TestViewportLayoutModel::itemIsTheOnlyRole()
{
    ViewportLayoutModel model;
    QVERIFY(model.resize({2, 1}));
    QCOMPARE(model.roleNames().values(), (QList<QByteArray>{"layoutItem"}));
    const auto index = model.index(0, 1);
    QCOMPARE(index.data(ViewportLayoutModel::LayoutItem).value<ViewportLayoutItem *>(), model.get(1));
    QVERIFY(!index.data(Qt::DisplayRole).isValid());
}

void TestViewportLayoutModel::editingAnItemNotifiesTheModel()
{
    ViewportLayoutModel model;
    QVERIFY(model.resize({2, 2}));
    QSignalSpy dataChanges(&model, &QAbstractItemModel::dataChanged);
    QSignalSpy spans(&model, &ViewportLayoutModel::spansChanged);
    QSignalSpy modelChanges(&model, &ViewportLayoutModel::changed);
    auto *item = model.get(0);
    QSignalSpy itemGeometry(item, &ViewportLayoutItem::geometryChanged);
    QSignalSpy itemData(item, &ViewportLayoutItem::dataChanged);
    int optionsChanges = 0;
    connect(item, &ViewportLayoutItem::avFormatOptionsChanged, this, [&optionsChanges] {
        ++optionsChanges;
    });

    item->setUrl(QStringLiteral("stream"));
    item->setVolume(0.5);
    item->setVolume(0.5);
    item->setVolume(2.0);
    QCOMPARE(optionsChanges, 0);
    item->setAVFormatOptions({{QStringLiteral("probesize"), 1024}});
    QCOMPARE(optionsChanges, 1);
    QCOMPARE(item->volume(), 2.0);
    QCOMPARE(itemData.size(), 4);
    QCOMPARE(itemGeometry.size(), 0);
    QCOMPARE(modelChanges.size(), 4);
    QCOMPARE(spans.size(), 0);

    item->setRowSpan(2);
    QCOMPARE(itemGeometry.size(), 1);
    QCOMPARE(itemData.size(), 4);
    QCOMPARE(spans.size(), 1);
    QCOMPARE(modelChanges.size(), 5);

    QCOMPARE(dataChanges.size(), 0);
}

void TestViewportLayoutModel::spansWrittenToItemsAreNormalized()
{
    ViewportLayoutModel model;
    QVERIFY(model.resize({4, 3}));
    QCOMPARE(model.get(-1), nullptr);
    QCOMPARE(model.get(12), nullptr);
    QCOMPARE(model.get(model.index(1, 2)), model.get(6));
    const auto span = [&model](int row, int column) {
        return model.span(model.index(row, column));
    };

    QSignalSpy spans(&model, &ViewportLayoutModel::spansChanged);
    QSignalSpy modelChanges(&model, &ViewportLayoutModel::changed);
    auto *anchor = model.get(model.index(0, 1));
    anchor->setColumnSpan(2);
    anchor->setRowSpan(2);
    QCOMPARE(span(0, 1), QSize(2, 2));
    QCOMPARE(spans.size(), 2);
    QCOMPARE(modelChanges.size(), 2);

    model.get(model.index(1, 2))->setRowSpan(2);
    QCOMPARE(span(1, 2), QSize(1, 1));
    QCOMPARE(span(0, 1), QSize(2, 2));

    model.get(model.index(2, 3))->setColumnSpan(2);
    QCOMPARE(span(2, 3), QSize(1, 1));

    auto *later = model.get(model.index(2, 0));
    later->setColumnSpan(2);
    QCOMPARE(span(2, 0), QSize(2, 1));
    later->setRowSpan(2);
    QCOMPARE(span(2, 0), QSize(1, 1));
    later->setColumnSpan(2);
    model.get(model.index(1, 0))->setRowSpan(2);
    QCOMPARE(span(1, 0), QSize(1, 2));
    QCOMPARE(span(2, 0), QSize(1, 1));

    model.get(model.index(0, 0))->setColumnSpan(2);
    QCOMPARE(span(0, 0), QSize(2, 1));
    QCOMPARE(span(0, 1), QSize(1, 1));
    QCOMPARE(span(1, 0), QSize(1, 2));

    model.get(model.index(0, 0))->setColumnSpan(0);
    QCOMPARE(span(0, 0), QSize(1, 1));
    model.get(model.index(1, 0))->setColumnSpan(-3);
    QCOMPARE(span(1, 0), QSize(1, 1));
}

void TestViewportLayoutModel::earlierMergeWinsCollision()
{
    // The last column and the last row are both merged, as only a hand-edited preset can hold.
    // The column starts earlier in row-major order.
    QVariantList items;
    for (int i = 0; i < 9; ++i) {
        items.append(QVariantMap{});
    }
    items[2] = QVariantMap{{QStringLiteral("rowSpan"), 3}};
    items[6] = QVariantMap{{QStringLiteral("columnSpan"), 3}};

    ViewportLayoutModel model;
    QSignalSpy spans(&model, &ViewportLayoutModel::spansChanged);
    model.fromJSValue(QVariantMap{
        {QStringLiteral("size"), QVariantMap{{QStringLiteral("width"), 3}, {QStringLiteral("height"), 3}}},
        {QStringLiteral("items"), items}
    });
    QCOMPARE(model.span(model.index(0, 2)), QSize(1, 3));
    QCOMPARE(model.span(model.index(2, 0)), QSize(1, 1));
    QCOMPARE(spans.size(), 1);

    const QVariantList saved = model.toJSValue().value(QStringLiteral("items")).toList();
    QCOMPARE(saved.at(2).toMap().value(QStringLiteral("rowSpan")).toInt(), 3);
    QCOMPARE(saved.at(6).toMap().value(QStringLiteral("columnSpan")).toInt(), 1);
}

void TestViewportLayoutModel::mergeAndUnmergeKeepViewportData()
{
    ViewportLayoutModel model;
    QVERIFY(model.resize({4, 3}));
    const QRect cells(1, 0, 2, 2);
    const auto anchor = model.index(0, 1);
    const auto covered = model.index(1, 2);
    model.get(covered)->setUrl(QStringLiteral("covered"));
    QSignalSpy spans(&model, &ViewportLayoutModel::spansChanged);
    QSignalSpy modelChanges(&model, &ViewportLayoutModel::changed);

    QVERIFY(model.merge(cells));
    QCOMPARE(model.span(anchor), cells.size());
    QCOMPARE(model.get(anchor)->columnSpan(), 2);
    QCOMPARE(model.get(anchor)->rowSpan(), 2);
    QCOMPARE(model.span(covered), QSize(1, 1));
    QCOMPARE(model.get(covered)->url(), QStringLiteral("covered"));

    QVERIFY(!model.unmerge(covered));
    QVERIFY(model.unmerge(anchor));
    QCOMPARE(model.span(anchor), QSize(1, 1));
    QCOMPARE(model.get(covered)->url(), QStringLiteral("covered"));
    QCOMPARE(spans.size(), 2);
    QCOMPARE(modelChanges.size(), 2);
}

void TestViewportLayoutModel::rejectsInvalidMerges()
{
    ViewportLayoutModel model;
    QVERIFY(model.resize({4, 4}));
    QVERIFY(model.merge({1, 1, 2, 2}));
    QSignalSpy spans(&model, &ViewportLayoutModel::spansChanged);

    QVERIFY(!model.merge({}));
    QVERIFY(!model.merge({0, 0, 1, 1}));
    QVERIFY(!model.merge({-1, 0, 2, 2}));
    QVERIFY(!model.merge({3, 2, 2, 2}));
    QVERIFY(!model.merge({2, 2, 2, 2}));
    QVERIFY(!model.merge({1, 1, 2, 2}));
    QVERIFY(!model.unmerge({}));
    QVERIFY(!model.unmerge(model.index(0, 0)));
    QCOMPARE(spans.size(), 0);
}

void TestViewportLayoutModel::mergeAbsorbsFullyContainedBlocks()
{
    ViewportLayoutModel model;
    QVERIFY(model.resize({4, 4}));
    const auto inner = model.index(1, 1);
    const auto viewport = model.index(2, 2);
    model.get(viewport)->setUrl(QStringLiteral("covered"));
    QVERIFY(model.merge({1, 1, 2, 2}));
    const QRect whole(0, 0, 4, 4);
    QVERIFY(model.merge(whole));
    QCOMPARE(model.span(model.index(0, 0)), whole.size());
    QCOMPARE(model.span(inner), QSize(1, 1));
    QVERIFY(model.unmerge(model.index(0, 0)));
    QCOMPARE(model.span(inner), QSize(1, 1));
    QCOMPARE(model.get(viewport)->url(), QStringLiteral("covered"));
}

void TestViewportLayoutModel::toggleMergeUnmergesExactViewport()
{
    ViewportLayoutModel model;
    QVERIFY(model.resize({3, 3}));
    const QRect cells(0, 0, 2, 2);
    const auto anchor = model.index(0, 0);

    QVERIFY(!model.canToggleMerge({}));
    QVERIFY(!model.canToggleMerge({1, 1, 1, 1}));
    QVERIFY(!model.toggleMerge({1, 1, 1, 1}));

    QVERIFY(model.canToggleMerge(cells));
    QVERIFY(model.toggleMerge(cells));
    QCOMPARE(model.span(anchor), cells.size());

    QVERIFY(!model.canToggleMerge({1, 1, 2, 2}));
    QVERIFY(!model.toggleMerge({1, 1, 2, 2}));
    QVERIFY(model.toggleMerge({0, 0, 3, 2}));
    QCOMPARE(model.span(anchor), QSize(3, 2));

    QVERIFY(model.canToggleMerge({0, 0, 3, 2}));
    QVERIFY(model.toggleMerge({0, 0, 3, 2}));
    QCOMPARE(model.span(anchor), QSize(1, 1));
}

void TestViewportLayoutModel::sanitizesHandEditedPresetJson()
{
    ViewportLayoutModel model;
    // Anchor at 0, legacy negative span on 1 with "visible": 1, out-of-range volume and oversized
    // span on 2, and a span on 3 colliding with the merge of 0.
    const QVariantList items{
        QVariantMap{
            {QStringLiteral("url"), QStringLiteral("rtsp://cam0")},
            {QStringLiteral("columnSpan"), 2},
            {QStringLiteral("rowSpan"), 2},
            {QStringLiteral("visible"), 0}
        },
        QVariantMap{
            {QStringLiteral("columnSpan"), -1},
            {QStringLiteral("rowSpan"), 0},
            {QStringLiteral("visible"), 1}
        },
        QVariantMap{
            {QStringLiteral("volume"), -5.0},
            {QStringLiteral("columnSpan"), 99}
        },
        QVariantMap{
            {QStringLiteral("columnSpan"), 2},
            {QStringLiteral("rowSpan"), 2}
        }
    };

    model.fromJSValue(QVariantMap{
        {QStringLiteral("size"), QVariantMap{{QStringLiteral("width"), 3}, {QStringLiteral("height"), 3}}},
        {QStringLiteral("aspectRatio"), QVariantMap{{QStringLiteral("width"), 4}, {QStringLiteral("height"), 3}}},
        {QStringLiteral("items"), items}
    });

    QCOMPARE(model.size(), QSize(3, 3));
    QCOMPARE(model.aspectRatio(), QSize(4, 3));
    QCOMPARE(model.span(model.index(0, 0)), QSize(2, 2));
    QCOMPARE(model.get(1)->columnSpan(), 1);
    QCOMPARE(model.get(1)->rowSpan(), 1);
    QCOMPARE(model.get(2)->columnSpan(), 1);
    QCOMPARE(model.get(2)->volume(), -5.0);
    QCOMPARE(model.get(3)->columnSpan(), 1);
    QCOMPARE(model.get(3)->rowSpan(), 1);

    const QVariantMap saved = model.toJSValue();
    const QVariantList savedItems = saved.value(QStringLiteral("items")).toList();
    QCOMPARE(savedItems.size(), 9);
    QCOMPARE(savedItems.first().toMap().value(QStringLiteral("url")).toString(), QStringLiteral("rtsp://cam0"));
    QVERIFY(!savedItems.first().toMap().contains(QStringLiteral("visible")));
}

void TestViewportLayoutModel::presetWithoutSizeFitsItemsIntoSquare_data()
{
    QTest::addColumn<QVariant>("size");
    QTest::addColumn<int>("items");
    QTest::addColumn<int>("side");
    const auto size = [](int width, int height) {
        return QVariant(QVariantMap{{QStringLiteral("width"), width}, {QStringLiteral("height"), height}});
    };
    QTest::newRow("missing") << QVariant() << 5 << 3;
    QTest::newRow("garbage") << QVariant(QStringLiteral("3x3")) << 4 << 2;
    QTest::newRow("zero-width") << size(0, 3) << 9 << 3;
    QTest::newRow("negative") << size(-2, 2) << 10 << 4;
    QTest::newRow("no-items") << QVariant() << 0 << 1;
}

void TestViewportLayoutModel::presetWithoutSizeFitsItemsIntoSquare()
{
    QFETCH(QVariant, size);
    QFETCH(int, items);
    QFETCH(int, side);
    QVariantList savedItems;
    for (int i = 0; i < items; ++i) {
        savedItems.append(QVariantMap{{QStringLiteral("url"), QString::number(i)}});
    }

    ViewportLayoutModel model;
    model.fromJSValue(QVariantMap{{QStringLiteral("size"), size}, {QStringLiteral("items"), savedItems}});
    QCOMPARE(model.size(), QSize(side, side));
    for (int i = 0; i < items; ++i) {
        QCOMPARE(model.get(i)->url(), QString::number(i));
    }
    QCOMPARE(model.toJSValue().value(QStringLiteral("size")).toMap().value(QStringLiteral("width")).toInt(), side);
}

void TestViewportLayoutModel::collectionReportsChanged()
{
    ViewportLayoutCollectionModel collection;
    QSignalSpy counts(&collection, &ViewportLayoutCollectionModel::countChanged);
    QSignalSpy changes(&collection, &ViewportLayoutCollectionModel::changed);

    auto *model = collection.append();
    QCOMPARE(counts.size(), 1);
    QCOMPARE(counts.last().at(0).toInt(), 1);
    QCOMPARE(changes.size(), 1);

    model->setAspectRatio({4, 3});
    QCOMPARE(counts.size(), 1);
    QCOMPARE(changes.size(), 2);

    collection.fromJSValue(collection.toJSValue());
    QCOMPARE(collection.get(0)->aspectRatio(), QSize(4, 3));
    QCOMPARE(changes.size(), 3);

    collection.remove(0);
    QCOMPARE(counts.last().at(0).toInt(), 0);
    QCOMPARE(changes.size(), 4);
}

void TestViewportLayoutModel::collectionRestoresRectangularMerges()
{
    ViewportLayoutCollectionModel collection;
    auto *model = collection.append();
    QVERIFY(model->resize({4, 3}));
    const QRect wide(1, 0, 3, 1);
    const QRect tall(0, 1, 1, 2);
    QVERIFY(model->merge(wide));
    QVERIFY(model->merge(tall));
    model->get(model->index(2, 0))->setUrl(QStringLiteral("covered"));

    collection.fromJSValue(collection.toJSValue());
    QCOMPARE(collection.count(), 1);
    const auto *restored = collection.get(0);
    QCOMPARE(restored->size(), QSize(4, 3));
    QCOMPARE(restored->span(restored->index(0, 1)), wide.size());
    QCOMPARE(restored->span(restored->index(1, 0)), tall.size());
    QCOMPARE(restored->span(restored->index(1, 1)), QSize(1, 1));
    QCOMPARE(restored->get(restored->index(2, 0))->url(), QStringLiteral("covered"));
}

void TestViewportLayoutModel::collectionRestoresLargeLayout()
{
    ViewportLayoutCollectionModel collection;
    auto *model = collection.append();
    QVERIFY(model->resize({20, 20}));
    model->get(model->index(19, 19))->setUrl(QStringLiteral("last"));

    collection.fromJSValue(collection.toJSValue());
    const auto *restored = collection.get(0);
    QCOMPARE(restored->size(), QSize(20, 20));
    QCOMPARE(restored->get(restored->index(19, 19))->url(), QStringLiteral("last"));
}

void TestViewportLayoutModel::clippedMergeIsUnmergedForGood_data()
{
    QTest::addColumn<QSize>("smaller");
    QTest::addColumn<bool>("keep");
    QTest::newRow("column-discard") << QSize(4, 5) << false;
    QTest::newRow("column-keep") << QSize(4, 5) << true;
    QTest::newRow("row-discard") << QSize(5, 4) << false;
    QTest::newRow("row-keep") << QSize(5, 4) << true;
    QTest::newRow("corner-discard") << QSize(4, 4) << false;
    QTest::newRow("corner-keep") << QSize(4, 4) << true;
    QTest::newRow("whole-merge-discard") << QSize(3, 3) << false;
    QTest::newRow("whole-merge-keep") << QSize(3, 3) << true;
}

void TestViewportLayoutModel::clippedMergeIsUnmergedForGood()
{
    QFETCH(QSize, smaller);
    QFETCH(bool, keep);
    ViewportLayoutModel model;
    QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
    QVERIFY(model.resize({5, 5}));
    const QRect retainedMerge(0, 0, 3, 3);
    const QRect clippedMerge(3, 3, 2, 2);
    QVERIFY(model.merge(retainedMerge));
    QVERIFY(model.merge(clippedMerge));
    model.get(model.index(4, 4))->setUrl(QStringLiteral("cropped"));
    // Announced while the cells are still there
    QVector<QSize> spans;
    connect(&model, &ViewportLayoutModel::spansChanged, this, [&] {
        spans.append(model.size());
    });

    QVERIFY(model.resize(smaller, keep ? ViewportLayoutModel::CropPolicy::Keep : ViewportLayoutModel::CropPolicy::Discard));
    QCOMPARE(model.span(model.index(0, 0)), retainedMerge.size());
    if (model.index(3, 3).isValid()) {
        QCOMPARE(model.span(model.index(3, 3)), QSize(1, 1));
    }
    QCOMPARE(spans, (QVector<QSize>{{5, 5}}));

    QVERIFY(model.resize({5, 5}));
    QCOMPARE(model.span(model.index(0, 0)), retainedMerge.size());
    QCOMPARE(model.span(model.index(3, 3)), QSize(1, 1));
    QCOMPARE(model.get(model.index(4, 4))->url(), keep ? QStringLiteral("cropped") : QString());
    QCOMPARE(spans.size(), 1);
}

QTEST_GUILESS_MAIN(TestViewportLayoutModel)
#include "tst_viewportlayoutmodel.moc"
