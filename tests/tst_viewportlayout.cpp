#include "viewportlayout.h"

#include <cmath>

#include <memory>

#include <QCoreApplication>
#include <QEvent>
#include <QFocusEvent>
#include <QImage>
#include <QMouseEvent>
#include <QQmlEngine>
#include <QQuickRenderControl>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>

#include "viewport.h"

namespace {

struct Scene {
    Scene()
    {
        QQmlComponent component(&engine);
        component.setData(R"(
            import QtQuick 2.12
            import CCTV_Viewer.Templates 1.0
            import CCTV_Viewer.Models 1.0

            Item {
                property bool mirrorInterface: false
                LayoutMirroring.enabled: mirrorInterface
                LayoutMirroring.childrenInherit: true

                ViewportLayout {
                    id: viewportLayout
                    width: 601
                    height: 321
                    readonly property bool inheritedMirroring: LayoutMirroring.enabled
                    model: ViewportLayoutModel {}

                    function readSelectedIndexesFromJs() {
                        const out = [];
                        for (let i = 0; i < selectedIndexes.length; ++i) {
                            out.push(selectedIndexes[i]);
                        }
                        return out;
                    }

                    delegate: Rectangle {
                        property string initialUrl
                        property bool initialized: false
                        readonly property int cellIndex: index
                        readonly property int cellRow: row
                        readonly property int cellColumn: column
                        readonly property string cellUrl: model.url
                        readonly property real cellVolume: volume
                        readonly property int globalValue: Math.max(row, column) + 1
                        readonly property var attachedLayout: ViewportLayout.layout
                        readonly property bool current: ViewportLayout.isCurrentItem
                        readonly property bool selected: ViewportLayout.selected
                        readonly property bool expanded: ViewportLayout.fullScreen
                        readonly property bool selectionHighlighted: viewportLayout.multiSelection && ViewportLayout.selected
                        color: (row + column) % 2 ? "lime" : "cyan"
                        activeFocusOnTab: viewportLayout.fullScreenIndex < 0 || ViewportLayout.fullScreen
                        Component.onCompleted: {
                            initialUrl = model.url;
                            initialized = index >= 0 && row >= 0 && column >= 0 && parent !== null;
                        }
                        function writeModelUrl(next) {
                            model.url = next;
                        }
                        function writeRoleVolume(next) {
                            volume = next;
                        }
                        function setAttachedFullScreen(next) {
                            ViewportLayout.fullScreen = next;
                        }
                        MouseArea { anchors.fill: parent; acceptedButtons: Qt.NoButton }
                    }
                }
            }
        )", QUrl());
        root.reset(component.create());
        error = component.errorString();
        container = qobject_cast<QQuickItem *>(root.get());
        if (container) {
            container->setParentItem(window.contentItem());
            layout = container->findChild<ViewportLayout *>();
        }
    }

    void polish() { renderControl.polishItems(); }

    void focusWindow()
    {
        QFocusEvent event(QEvent::FocusIn);
        QCoreApplication::sendEvent(&window, &event);
    }

    bool useZoomDelegate()
    {
        zoomDelegate.setData(R"(
            import QtQuick 2.12
            import CCTV_Viewer.Templates 1.0

            Viewport {
                readonly property ViewportLayout layout: ViewportLayout.layout
                contentZoomEnabled: ViewportLayout.fullScreen
                                    || (layout.model ? layout.model.size === Qt.size(1, 1) : false)
                activeFocusOnTab: layout.fullScreenIndex < 0 || ViewportLayout.fullScreen
            }
        )", QUrl());
        if (!zoomDelegate.isReady()) {
            return false;
        }
        layout->setDelegate(&zoomDelegate);
        return true;
    }

    void wheel(QPoint point, QPoint delta, Qt::KeyboardModifiers modifiers = Qt::ControlModifier)
    {
        QWheelEvent event(point, window.mapToGlobal(point), {}, delta, Qt::NoButton, modifiers, Qt::NoScrollPhase, false);
        QCoreApplication::sendEvent(&window, &event);
    }

    void dragTo(QPoint point, Qt::KeyboardModifiers modifiers)
    {
        QMouseEvent event(QEvent::MouseMove, point, point, window.mapToGlobal(point), Qt::NoButton, Qt::LeftButton, modifiers);
        QCoreApplication::sendEvent(&window, &event);
    }

    QQuickRenderControl renderControl;
    QQuickWindow window{&renderControl};
    QQmlEngine engine;
    QQmlComponent zoomDelegate{&engine};
    std::unique_ptr<QObject> root;
    QQuickItem *container = nullptr;
    ViewportLayout *layout = nullptr;
    QString error;
};

class WarningLog
{
public:
    WarningLog() { s_previous = qInstallMessageHandler(handle); }
    ~WarningLog() { qInstallMessageHandler(s_previous); }

    QStringList take() { return std::exchange(s_messages, {}); }

private:
    static void handle(QtMsgType type, const QMessageLogContext &context, const QString &message)
    {
        if (type == QtWarningMsg) {
            s_messages.append(message);
        }
        s_previous(type, context, message);
    }

    inline static QtMessageHandler s_previous = nullptr;
    inline static QStringList s_messages;
};

QPointF center(const QQuickItem *item)
{
    return item->position() + QPointF(item->width() / 2, item->height() / 2);
}

int indexAtPoint(const ViewportLayout &layout, QPointF point)
{
    return layout.indexAt(point.x(), point.y());
}

bool near(double first, double second)
{
    return std::abs(first - second) < 1e-6;
}

bool onPixel(double position, double dpr)
{
    const double pixel = position * dpr;
    return near(pixel, std::round(pixel));
}

}

class TestViewportLayout : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase();
    void sharesPixelBoundaries_data();
    void sharesPixelBoundaries();
    void snapsNegativeHalfPixelsTowardPositive();
    void hitTestResolvesMergedAnchors();
    void resizePreservesSurvivingDelegates();
    void delegateContextAndAttachedPropertiesWorkFromQml();
    void delegateOutlivesDiscardedItem();
    void mergePreservesAnchorAndRestoresCoveredViewport();
    void releasesDelegatesWhenModelIsDestroyed();
    void releasesDelegatesWhenDelegateIsDestroyed();
    void fullScreenExpandsExistingDelegateOverWholeLayout();
    void fullScreenReversesFromCurrentGeometry();
    void fullScreenExpandsInOneDimensionalLayout_data();
    void fullScreenExpandsInOneDimensionalLayout();
    void fullScreenRejectsLoneViewport_data();
    void fullScreenRejectsLoneViewport();
    void fullScreenExitsWhenTileIsUnavailable();
    void fullScreenKeepsFocusedTileTabStop();
    void toggleFullScreenAndClearSelectionActOnCurrentViewport();
    void arrowNavigationKeepsRowOrColumn_data();
    void arrowNavigationKeepsRowOrColumn();
    void arrowFocusDoesNotMoveWithModifiersOrFullScreen();
    void shiftSelectionIncludesWholeEndpoint();
    void selectionStaysWhenFocusGoesToSidebar();
    void mouseSelectsWholeBlocksAndTogglesFullScreen();
    void wheelZoomKeepsUnitScaleStep_data();
    void wheelZoomKeepsUnitScaleStep();
    void dragPansZoomedPictureWithControl();
    void mergeAndDeleteActOnSelectedViewports();
    void mergesRectangularSelection_data();
    void mergesRectangularSelection();
    void wholeLayoutMergeIsUnavailable();
    void mergeGrowsSelectedBlock_data();
    void mergeGrowsSelectedBlock();
    void followsSpansChangedInTheModel();
    void singleViewportIsCurrentWithoutClick();
};

void TestViewportLayout::initTestCase()
{
    // MOC spells the signal arguments of QMLAV_PROPERTY as QmlAVPropertyType<T>, a name QSignalSpy
    // cannot resolve on its own.
    qRegisterMetaType<int>("QmlAVPropertyType<int>");
    qRegisterMetaType<ViewportLayoutModel *>("QmlAVPropertyType<ViewportLayoutModel*>");
    QQuickWindow::setSceneGraphBackend(QSGRendererInterface::Software);
    qmlRegisterRevision<QQuickItem, 1>("CCTV_Viewer.Templates", 1, 0);
    qmlRegisterType<Viewport>("CCTV_Viewer.Templates", 1, 0, "Viewport");
    qmlRegisterType<ViewportLayout>("CCTV_Viewer.Templates", 1, 0, "ViewportLayout");
    qmlRegisterType<ViewportLayoutItem>("CCTV_Viewer.Models", 1, 0, "ViewportLayoutItem");
    qmlRegisterType<ViewportLayoutModel>("CCTV_Viewer.Models", 1, 0, "ViewportLayoutModel");
}

void TestViewportLayout::sharesPixelBoundaries_data()
{
    QTest::addColumn<bool>("mirroredInterface");
    QTest::newRow("normal-parent") << false;
    QTest::newRow("mirrored-parent") << true;
}

void TestViewportLayout::sharesPixelBoundaries()
{
    QFETCH(bool, mirroredInterface);
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    QVERIFY(scene.container->setProperty("mirrorInterface", mirroredInterface));
    QCOMPARE(layout.property("inheritedMirroring").toBool(), mirroredInterface);
    QVERIFY(layout.model()->resize({9, 9}));
    scene.polish();

    scene.container->setPosition({0.3, 0.4});
    scene.polish();
    const double dpr = scene.window.effectiveDevicePixelRatio();
    if (qgetenv("QT_SCALE_FACTOR") == "1.5") {
        QCOMPARE(dpr, 1.5);
    }
    QRectF bounds;
    for (int row = 0; row < 9; ++row) {
        for (int column = 0; column < 9; ++column) {
            const int index = row * 9 + column;
            const auto *tile = layout.itemAt(index);
            QVERIFY(tile);
            const QRectF rect = tile->mapRectToScene(tile->boundingRect());
            bounds |= rect;
            QVERIFY(onPixel(rect.left(), dpr));
            QVERIFY(onPixel(rect.right(), dpr));
            QVERIFY(onPixel(rect.top(), dpr));
            QVERIFY(onPixel(rect.bottom(), dpr));
            QCOMPARE(indexAtPoint(layout, center(tile)), index);
            if (column > 0) {
                const auto *other = layout.itemAt(row * 9 + column - 1);
                QVERIFY(near(tile->x(), other->x() + other->width()));
            }
            if (row > 0) {
                const auto *other = layout.itemAt((row - 1) * 9 + column);
                QVERIFY(near(tile->y(), other->y() + other->height()));
            }
        }
    }

    QVERIFY(layout.model()->merge({1, 1, 2, 2}));
    scene.window.resize(602, 322);
    scene.window.setColor(Qt::magenta);
    scene.renderControl.initialize(nullptr);
    const QImage frame = scene.renderControl.grab();
    QVERIFY(!frame.isNull());
    const auto toPixel = [dpr](double position) { return static_cast<int>(std::lround(position * dpr)); };
    const QRect pixels(toPixel(bounds.left()), toPixel(bounds.top()), toPixel(bounds.width()), toPixel(bounds.height()));
    QVERIFY(frame.rect().contains(pixels));
    int gaps = 0;
    for (int y = pixels.top(); y <= pixels.bottom(); ++y) {
        for (int x = pixels.left(); x <= pixels.right(); ++x) {
            const QRgb pixel = frame.pixel(x, y);
            gaps += pixel != qRgb(0, 255, 255) && pixel != qRgb(0, 255, 0);
        }
    }
    QCOMPARE(gaps, 0);
}

void TestViewportLayout::snapsNegativeHalfPixelsTowardPositive()
{
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    layout.setAspectRatio({1, 1});
    layout.setSize({32, 32});
    QVERIFY(layout.model()->resize({2, 2}));
    const double halfPixel = 0.5 / scene.window.effectiveDevicePixelRatio();
    scene.container->setPosition(QPointF(-halfPixel, -halfPixel));
    scene.polish();

    const auto *tile = layout.itemAt(0);
    QVERIFY(tile);
    const QPointF origin = tile->mapToScene(QPointF());
    QVERIFY(near(origin.x(), 0));
    QVERIFY(near(origin.y(), 0));
}

void TestViewportLayout::hitTestResolvesMergedAnchors()
{
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    auto &model = *layout.model();
    QVERIFY(model.resize({5, 3}));
    layout.setAspectRatio({1, 1});
    QVERIFY(model.merge({1, 1, 2, 2}));
    scene.polish();

    const int anchor = model.flatIndex(model.index(1, 1));
    const int covered = model.flatIndex(model.index(2, 2));
    const auto *tile = layout.itemAt(anchor);
    QVERIFY(tile);
    QCOMPARE(layout.itemAt(covered), tile);
    QCOMPARE(indexAtPoint(layout, tile->position() + QPointF(tile->width() - 1, tile->height() - 1)), anchor);
    QCOMPARE(layout.indexAt(0, layout.height() / 2), -1);
    const int topMid = model.flatIndex(model.index(0, 2));
    const auto *next = layout.itemAt(topMid);
    QCOMPARE(layout.indexAt(next->x(), center(next).y()), topMid);
    const auto *last = layout.itemAt(model.flatIndex(model.index(0, 4)));
    QCOMPARE(layout.indexAt(last->x() + last->width(), center(last).y()), -1);
}

void TestViewportLayout::resizePreservesSurvivingDelegates()
{
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    auto &model = *layout.model();
    QVERIFY(model.resize({4, 3}));
    model.get(model.index(1, 1))->setUrl(QStringLiteral("kept"));
    model.get(model.index(2, 3))->setUrl(QStringLiteral("cropped"));
    scene.polish();

    const QPointer<QQuickItem> kept = layout.itemAt(model.flatIndex(model.index(1, 1)));
    const QPointer<QQuickItem> cropped = layout.itemAt(model.flatIndex(model.index(2, 3)));
    QVERIFY(kept && cropped);
    QVERIFY(kept->property("initialized").toBool());
    QCOMPARE(kept->property("initialUrl").toString(), QStringLiteral("kept"));
    QCOMPARE(kept->property("cellIndex").toInt(), 5);
    QSignalSpy volume(kept, SIGNAL(cellVolumeChanged()));
    model.get(model.index(1, 1))->setVolume(0.5);
    QCOMPARE(kept->property("cellVolume").toDouble(), 0.5);
    QCOMPARE(volume.size(), 1);

    layout.setWidth(629);
    scene.polish();
    QCOMPARE(layout.itemAt(5), kept.data());
    QVERIFY(model.resize({2, 2}));
    // Flat index updates from 5 (row 1, col 1 in 4x3) to 3 (row 1, col 1 in 2x2)
    scene.polish();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(!cropped);
    QCOMPARE(layout.itemAt(3), kept.data());
    QCOMPARE(kept->property("cellIndex").toInt(), 3);
    QCOMPARE(kept->property("cellRow").toInt(), 1);
    QCOMPARE(kept->property("cellColumn").toInt(), 1);
    QVERIFY(model.resize({4, 3}));
    scene.polish();
    QCOMPARE(layout.itemAt(5), kept.data());
    QCOMPARE(kept->property("cellIndex").toInt(), 5);
    const auto *restored = layout.itemAt(11);
    QVERIFY(restored);
    QCOMPARE(restored->property("cellUrl").toString(), QStringLiteral("cropped"));
}

void TestViewportLayout::delegateContextAndAttachedPropertiesWorkFromQml()
{
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    auto &model = *layout.model();
    QVERIFY(model.resize({2, 2}));
    scene.polish();
    scene.focusWindow();

    auto *first = layout.itemAt(0);
    auto *last = layout.itemAt(3);
    QVERIFY(first && last);
    QCOMPARE(first->property("attachedLayout").value<ViewportLayout *>(), &layout);
    QCOMPARE(last->property("cellIndex").toInt(), 3);
    QCOMPARE(last->property("cellRow").toInt(), 1);
    QCOMPARE(last->property("cellColumn").toInt(), 1);
    // The injected context hides neither the global object nor the ids of the enclosing component
    QCOMPARE(last->property("globalValue").toInt(), 2);
    QCOMPARE(last->property("selectionHighlighted"), QVariant(false));

    QVERIFY(QMetaObject::invokeMethod(first, "writeModelUrl", Q_ARG(QVariant, QStringLiteral("rtsp://cam0"))));
    QVERIFY(QMetaObject::invokeMethod(first, "writeRoleVolume", Q_ARG(QVariant, 0.75)));
    QCOMPARE(model.get(0)->url(), QStringLiteral("rtsp://cam0"));
    QCOMPARE(model.get(0)->volume(), 0.75);
    QCOMPARE(first->property("cellUrl").toString(), QStringLiteral("rtsp://cam0"));
    QCOMPARE(first->property("cellVolume").toDouble(), 0.75);

    layout.setCurrentIndex(3);
    QCOMPARE(layout.currentIndex(), 3);
    QCOMPARE(layout.currentItem(), last);
    QVERIFY(last->property("current").toBool());
    QVERIFY(last->property("selected").toBool());
    QVERIFY(!first->property("current").toBool());

    QVERIFY(QMetaObject::invokeMethod(last, "setAttachedFullScreen", Q_ARG(QVariant, true)));
    QCOMPARE(layout.fullScreenIndex(), 3);
    QCOMPARE(layout.fullScreenItem(), last);
    QVERIFY(last->property("expanded").toBool());

    QVERIFY(QMetaObject::invokeMethod(last, "setAttachedFullScreen", Q_ARG(QVariant, false)));
    QCOMPARE(layout.fullScreenIndex(), -1);
    QCOMPARE(layout.fullScreenItem(), nullptr);
    QVERIFY(!last->property("expanded").toBool());

    first->forceActiveFocus();
    QTest::keyClick(&scene.window, Qt::Key_Right, Qt::ShiftModifier);
    QTest::keyClick(&scene.window, Qt::Key_Down, Qt::ShiftModifier);
    QVariant jsSelected;
    QVERIFY(QMetaObject::invokeMethod(&layout, "readSelectedIndexesFromJs", Q_RETURN_ARG(QVariant, jsSelected)));
    QCOMPARE(jsSelected.toList(), (QVariantList{0, 1, 2, 3}));
}

void TestViewportLayout::delegateOutlivesDiscardedItem()
{
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    auto &model = *layout.model();
    QVERIFY(model.resize({2, 2}));
    model.get(3)->setVolume(0.5);
    scene.polish();
    const QPointer<QQuickItem> last = layout.itemAt(3);
    QVERIFY(last);
    QCOMPARE(last->property("cellVolume").toDouble(), 0.5);

    // The model deletes the item before the layout retires its delegate on the next polish.
    // The bindings of the delegate, through `model` and unqualified, stay resolvable.
    WarningLog warnings;
    QVERIFY(model.resize({1, 1}, ViewportLayoutModel::CropPolicy::Discard));
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(last);
    QCOMPARE(last->property("cellVolume").toDouble(), 0.0);
    scene.polish();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(!last);
    QCOMPARE(warnings.take(), QStringList{});
}

void TestViewportLayout::mergePreservesAnchorAndRestoresCoveredViewport()
{
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    auto &model = *layout.model();
    QVERIFY(model.resize({3, 3}));
    const int anchorIndex = 0;
    const int coveredIndex = 4;
    model.get(coveredIndex)->setUrl(QStringLiteral("covered"));
    scene.polish();

    const QPointer<QQuickItem> anchor = layout.itemAt(anchorIndex);
    const QPointer<QQuickItem> covered = layout.itemAt(coveredIndex);
    QVERIFY(anchor && covered);
    QVERIFY(model.merge({0, 0, 2, 2}));
    scene.polish();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(!covered);
    QCOMPARE(layout.itemAt(coveredIndex), anchor.data());
    QVERIFY(model.unmerge(model.modelIndex(anchorIndex)));
    scene.polish();
    QCOMPARE(layout.itemAt(anchorIndex), anchor.data());
    const auto *restored = layout.itemAt(coveredIndex);
    QVERIFY(restored && restored != anchor);
    QCOMPARE(restored->property("cellUrl").toString(), QStringLiteral("covered"));
}

void TestViewportLayout::releasesDelegatesWhenModelIsDestroyed()
{
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    auto model = std::make_unique<ViewportLayoutModel>();
    QVERIFY(model->resize({2, 2}));
    layout.setModel(model.get());
    scene.polish();
    const QPointer<QQuickItem> tile = layout.itemAt(0);
    QVERIFY(tile);

    QSignalSpy modelChanges(&layout, &ViewportLayout::modelChanged);
    WarningLog warnings;
    model.reset();
    QCOMPARE(warnings.take(), QStringList{});
    QCOMPARE(layout.model(), nullptr);
    QCOMPARE(modelChanges.size(), 1);
    QCOMPARE(modelChanges.at(0).at(0).value<ViewportLayoutModel *>(), nullptr);
    scene.polish();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(!tile);
    QCOMPARE(layout.indexAt(100, 100), -1);
}

void TestViewportLayout::releasesDelegatesWhenDelegateIsDestroyed()
{
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    QVERIFY(layout.model()->resize({2, 2}));
    auto delegate = std::make_unique<QQmlComponent>(&scene.engine);
    delegate->setData("import QtQuick 2.12\nItem {}", QUrl());
    layout.setDelegate(delegate.get());
    scene.polish();
    const QPointer<QQuickItem> tile = layout.itemAt(0);
    QVERIFY(tile);

    int delegateChanges = 0;
    connect(&layout, &ViewportLayout::delegateChanged, &layout, [&delegateChanges] {
        ++delegateChanges;
    });
    WarningLog warnings;
    delegate.reset();
    QCOMPARE(warnings.take(), QStringList{});
    QCOMPARE(layout.delegate(), nullptr);
    QCOMPARE(delegateChanges, 1);
    scene.polish();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(!tile);
}

void TestViewportLayout::fullScreenExpandsExistingDelegateOverWholeLayout()
{
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    auto &model = *layout.model();
    QVERIFY(model.resize({4, 3}));
    QVERIFY(model.merge({1, 1, 2, 2}));
    scene.polish();

    const int anchor = model.flatIndex(model.index(1, 1));
    const int covered = model.flatIndex(model.index(2, 2));
    const int peerIndex = 0;
    const QPointer<QQuickItem> tile = layout.itemAt(anchor);
    const QPointer<QQuickItem> peer = layout.itemAt(peerIndex);
    QVERIFY(tile && peer);
    const QRectF tileBounds(tile->position(), tile->size());
    const QRectF peerBounds(peer->position(), peer->size());
    // The cells leave bars above and below: the expanded viewport takes them as well
    const QRectF whole(0, 0, layout.width(), layout.height());
    QVERIFY(peerBounds.top() > 0);
    QCOMPARE(layout.indexAt(0, 0), -1);
    QSignalSpy changes(&layout, &ViewportLayout::fullScreenIndexChanged);
    QSignalSpy peerVisibility(peer, &QQuickItem::visibleChanged);

    layout.setFullScreenIndex(covered);
    layout.setFullScreenIndex(anchor);
    scene.polish();
    QCOMPARE(changes.size(), 1);
    QCOMPARE(layout.fullScreenIndex(), anchor);
    QCOMPARE(layout.fullScreenItem(), tile.data());
    QCOMPARE(layout.itemAt(anchor), tile.data());
    QCOMPARE(layout.itemAt(peerIndex), peer.data());
    QCOMPARE(QRectF(tile->position(), tile->size()), tileBounds);
    QTRY_COMPARE(QRectF(tile->position(), tile->size()), whole);
    QCOMPARE(QRectF(peer->position(), peer->size()), peerBounds);
    QVERIFY(tile->z() > peer->z());
    QVERIFY(tile->property("expanded").toBool());
    QCOMPARE(indexAtPoint(layout, center(peer)), anchor);
    QCOMPARE(layout.indexAt(0, 0), anchor);

    layout.setFullScreenIndex(-1);
    scene.polish();
    QCOMPARE(layout.fullScreenIndex(), -1);
    QCOMPARE(layout.fullScreenItem(), nullptr);
    QCOMPARE(layout.itemAt(anchor), tile.data());
    QCOMPARE(QRectF(tile->position(), tile->size()), whole);
    QVERIFY(tile->z() > peer->z());
    QCOMPARE(indexAtPoint(layout, center(peer)), anchor);
    QCOMPARE(layout.indexAt(0, 0), anchor);
    QTRY_COMPARE(QRectF(tile->position(), tile->size()), tileBounds);
    QCOMPARE(layout.indexAt(0, 0), -1);
    QCOMPARE(tile->z(), peer->z());
    QVERIFY(!tile->property("expanded").toBool());
    QCOMPARE(indexAtPoint(layout, center(peer)), peerIndex);
    QCOMPARE(changes.size(), 2);
    QCOMPARE(peerVisibility.size(), 0);
}

void TestViewportLayout::fullScreenReversesFromCurrentGeometry()
{
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    auto &model = *layout.model();
    QVERIFY(model.resize({3, 3}));
    scene.polish();

    const int index = 4;
    const auto *tile = layout.itemAt(index);
    QVERIFY(tile);
    const QRectF original(tile->position(), tile->size());
    layout.setFullScreenIndex(index);
    QCOMPARE(layout.fullScreenIndex(), index);
    scene.polish();
    QTRY_VERIFY(tile->width() > original.width());
    const QRectF current(tile->position(), tile->size());

    layout.setFullScreenIndex(-1);
    scene.polish();
    QCOMPARE(QRectF(tile->position(), tile->size()), current);
    QTRY_COMPARE(QRectF(tile->position(), tile->size()), original);
    QCOMPARE(tile->z(), 0.0);
}

void TestViewportLayout::fullScreenExpandsInOneDimensionalLayout_data()
{
    QTest::addColumn<QSize>("size");
    QTest::newRow("single-row") << QSize(2, 1);
    QTest::newRow("single-column") << QSize(1, 2);
}

void TestViewportLayout::fullScreenExpandsInOneDimensionalLayout()
{
    QFETCH(QSize, size);
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    QVERIFY(layout.model()->resize(size));
    scene.polish();
    const auto *tile = layout.itemAt(1);
    QVERIFY(tile);
    const QRectF whole(0, 0, layout.width(), layout.height());
    QVERIFY(tile->width() * tile->height() < whole.width() * whole.height() / 2);

    layout.setCurrentIndex(1);
    QVERIFY(layout.toggleFullScreen());
    QCOMPARE(layout.fullScreenIndex(), 1);
    scene.polish();
    QTRY_COMPARE(QRectF(tile->position(), tile->size()), whole);
}

void TestViewportLayout::fullScreenRejectsLoneViewport_data()
{
    QTest::addColumn<QSize>("size");
    QTest::newRow("single-cell") << QSize(1, 1);
    QTest::newRow("merged-layout") << QSize(2, 2);
}

void TestViewportLayout::fullScreenRejectsLoneViewport()
{
    QFETCH(QSize, size);
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    auto &model = *layout.model();
    QVERIFY(model.resize(size));
    QVERIFY(size == QSize(1, 1) || model.merge(QRect(QPoint(), size)));
    scene.polish();
    QVERIFY(layout.itemAt(0));
    QSignalSpy changes(&layout, &ViewportLayout::fullScreenIndexChanged);
    layout.setFullScreenIndex(0);
    QCOMPARE(layout.fullScreenIndex(), -1);
    layout.setCurrentIndex(0);
    QCOMPARE(layout.currentIndex(), 0);
    QVERIFY(!layout.toggleFullScreen());
    QCOMPARE(layout.fullScreenIndex(), -1);
    QCOMPARE(changes.size(), 0);
}

void TestViewportLayout::toggleFullScreenAndClearSelectionActOnCurrentViewport()
{
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    QVERIFY(layout.model()->resize({3, 3}));
    scene.polish();
    scene.focusWindow();

    // Called the way QML does it
    const auto toggleFullScreen = [&layout] {
        bool toggled = false;
        QMetaObject::invokeMethod(&layout, "toggleFullScreen", Q_RETURN_ARG(bool, toggled));
        return toggled;
    };

    QVERIFY(!toggleFullScreen());
    QCOMPARE(layout.fullScreenIndex(), -1);

    layout.setCurrentIndex(4);
    QVERIFY(toggleFullScreen());
    QCOMPARE(layout.fullScreenIndex(), 4);
    QVERIFY(toggleFullScreen());
    QCOMPARE(layout.fullScreenIndex(), -1);
    QCOMPARE(layout.currentIndex(), 4);

    QVERIFY(toggleFullScreen());
    auto *tile = layout.itemAt(4);
    QVERIFY(tile && tile->hasFocus());
    QVERIFY(QMetaObject::invokeMethod(&layout, "clearSelection"));
    QCOMPARE(layout.fullScreenIndex(), -1);
    QCOMPARE(layout.currentIndex(), -1);
    QVERIFY(layout.selectedIndexes().isEmpty());
    QVERIFY(!tile->hasFocus());
}

void TestViewportLayout::fullScreenExitsWhenTileIsUnavailable()
{
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    auto &model = *layout.model();
    QVERIFY(model.resize({3, 3}));
    scene.polish();
    QSignalSpy changes(&layout, &ViewportLayout::fullScreenIndexChanged);

    layout.setFullScreenIndex(8);
    QCOMPARE(layout.fullScreenIndex(), 8);
    QVERIFY(model.resize({2, 2}));
    scene.polish();
    QCOMPARE(layout.fullScreenIndex(), -1);
    QCOMPARE(changes.size(), 2);

    const int survivor = 0;
    const auto *tile = layout.itemAt(survivor);
    QVERIFY(tile);
    layout.setFullScreenIndex(survivor);
    QCOMPARE(layout.fullScreenIndex(), survivor);
    QVERIFY(model.resize({2, 1}));
    scene.polish();
    QCOMPARE(layout.fullScreenIndex(), survivor);
    QVERIFY(model.resize({1, 1}));
    scene.polish();
    QCOMPARE(layout.fullScreenIndex(), -1);
    QCOMPARE(layout.itemAt(survivor), tile);
    QCOMPARE(changes.size(), 4);

    QVERIFY(model.resize({2, 2}));
    scene.polish();
    layout.setFullScreenIndex(survivor);
    QCOMPARE(layout.fullScreenIndex(), survivor);
    layout.setVisible(false);
    QCOMPARE(layout.fullScreenIndex(), -1);
    layout.setFullScreenIndex(survivor);
    QCOMPARE(layout.fullScreenIndex(), -1);
    QCOMPARE(changes.size(), 6);
}

void TestViewportLayout::fullScreenKeepsFocusedTileTabStop()
{
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    QVERIFY(layout.model()->resize({2, 2}));
    scene.polish();
    scene.focusWindow();
    auto *tile = layout.itemAt(3);
    auto *peer = layout.itemAt(0);
    QVERIFY(tile && peer);
    const auto point = layout.mapToScene(center(tile)).toPoint();

    // The delegate binds activeFocusOnTab to the layout and to its attached object at once.
    // Qt Quick refuses to clear the tab stop of the active focus item, so the binding must
    // never see the two half-updated.
    WarningLog warnings;
    QSignalSpy tabStops(tile, &QQuickItem::activeFocusOnTabChanged);

    QTest::mouseDClick(&scene.window, Qt::LeftButton, Qt::NoModifier, point);
    scene.polish();
    QCOMPARE(layout.fullScreenIndex(), 3);
    QVERIFY(tile->hasActiveFocus());
    QVERIFY(tile->activeFocusOnTab());
    QVERIFY(!peer->activeFocusOnTab());

    QTest::mouseDClick(&scene.window, Qt::LeftButton, Qt::NoModifier, point);
    scene.polish();
    QCOMPARE(layout.fullScreenIndex(), -1);
    QVERIFY(peer->activeFocusOnTab());

    QTest::mouseDClick(&scene.window, Qt::LeftButton, Qt::NoModifier, point);
    scene.polish();
    QCOMPARE(layout.fullScreenIndex(), 3);
    QVERIFY(tile->hasActiveFocus());
    layout.setCurrentIndex(-1);
    QCOMPARE(layout.fullScreenIndex(), -1);

    QCOMPARE(warnings.take(), QStringList{});
    QCOMPARE(tabStops.size(), 0);

    peer->forceActiveFocus();
    QCOMPARE(layout.currentIndex(), 0);
    QVERIFY(QMetaObject::invokeMethod(tile, "setAttachedFullScreen", Q_ARG(QVariant, true)));
    QCOMPARE(layout.fullScreenIndex(), 3);
    QCOMPARE(layout.currentIndex(), 3);
    QVERIFY(tile->hasActiveFocus());
    QVERIFY(!peer->activeFocusOnTab());
    QCOMPARE(warnings.take(), QStringList{});
}

void TestViewportLayout::arrowNavigationKeepsRowOrColumn_data()
{
    QTest::addColumn<bool>("vertical");
    QTest::newRow("row-through-merge") << false;
    QTest::newRow("column-through-merge") << true;
}

void TestViewportLayout::arrowNavigationKeepsRowOrColumn()
{
    QFETCH(bool, vertical);
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    QVERIFY(scene.container->setProperty("mirrorInterface", true));
    auto &layout = *scene.layout;
    auto &model = *layout.model();
    QVERIFY(model.resize({4, 4}));
    QVERIFY(model.merge({1, 1, 2, 2}));
    scene.polish();

    auto *first = layout.itemAt(vertical ? 2 : 8);
    auto *merged = layout.itemAt(5);
    auto *last = layout.itemAt(vertical ? 14 : 11);
    QVERIFY(first && merged && last);
    QQuickItem content(first);
    scene.focusWindow();
    content.forceActiveFocus();
    QCOMPARE(scene.window.activeFocusItem(), &content);

    const auto forward = vertical ? Qt::Key_Down : Qt::Key_Right;
    const auto backward = vertical ? Qt::Key_Up : Qt::Key_Left;
    QTest::keyClick(&scene.window, forward);
    QCOMPARE(scene.window.activeFocusItem(), merged);
    QTest::keyClick(&scene.window, forward);
    QCOMPARE(scene.window.activeFocusItem(), last);
    QTest::keyClick(&scene.window, forward);
    QCOMPARE(scene.window.activeFocusItem(), last);
    QTest::keyClick(&scene.window, backward);
    QCOMPARE(scene.window.activeFocusItem(), merged);
    QTest::keyClick(&scene.window, backward);
    QCOMPARE(scene.window.activeFocusItem(), first);

    // With external focus on the merge there is no entry lane; start at its anchor
    merged->forceActiveFocus();
    QTest::keyClick(&scene.window, forward);
    QCOMPARE(scene.window.activeFocusItem(), layout.itemAt(vertical ? 13 : 7));
}

void TestViewportLayout::arrowFocusDoesNotMoveWithModifiersOrFullScreen()
{
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    auto &model = *layout.model();
    QVERIFY(model.resize({2, 2}));
    scene.polish();
    auto *first = layout.itemAt(0);
    auto *right = layout.itemAt(1);
    QVERIFY(first && right);
    scene.focusWindow();
    first->forceActiveFocus();
    QCOMPARE(scene.window.activeFocusItem(), first);

    QTest::keyClick(&scene.window, Qt::Key_Right, Qt::ShiftModifier);
    QCOMPARE(scene.window.activeFocusItem(), first);
    QCOMPARE(layout.selectedIndexes(), (QList<int>{0, 1}));
    QTest::keyClick(&scene.window, Qt::Key_Down, Qt::AltModifier);
    QCOMPARE(scene.window.activeFocusItem(), first);
    QCOMPARE(layout.selectedIndexes(), (QList<int>{0, 1}));
    layout.setFullScreenIndex(0);
    scene.polish();
    QTest::keyClick(&scene.window, Qt::Key_Right);
    QTest::keyClick(&scene.window, Qt::Key_Right, Qt::ShiftModifier);
    QCOMPARE(scene.window.activeFocusItem(), first);
    QCOMPARE(layout.selectedIndexes(), (QList<int>{0}));

    layout.setFullScreenIndex(-1);
    scene.polish();
    QTest::keyClick(&scene.window, Qt::Key_Right);
    QCOMPARE(scene.window.activeFocusItem(), right);
}

void TestViewportLayout::shiftSelectionIncludesWholeEndpoint()
{
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    auto &model = *layout.model();
    QVERIFY(model.resize({4, 4}));
    QVERIFY(model.merge({1, 1, 2, 2}));
    scene.polish();

    auto *first = layout.itemAt(2);
    auto *merged = layout.itemAt(5);
    QVERIFY(first && merged);
    scene.focusWindow();
    first->forceActiveFocus();
    QCOMPARE(layout.selectedIndexes(), (QList<int>{2}));
    QVERIFY(!layout.multiSelection());

    QTest::keyClick(&scene.window, Qt::Key_Down, Qt::ShiftModifier);
    QCOMPARE(scene.window.activeFocusItem(), first);
    QCOMPARE(layout.selectedIndexes(), (QList<int>{1, 2, 5}));
    QVERIFY(layout.multiSelection());
    QVERIFY(merged->property("selectionHighlighted").toBool());

    // As in the old view, only the endpoint spans determine the bounds
    QTest::keyClick(&scene.window, Qt::Key_Down, Qt::ShiftModifier);
    QCOMPARE(layout.selectedIndexes(), (QList<int>{2, 14}));
    QVERIFY(!merged->property("selectionHighlighted").toBool());
    QTest::keyClick(&scene.window, Qt::Key_Up, Qt::ShiftModifier);
    QCOMPARE(layout.selectedIndexes(), (QList<int>{1, 2, 5}));
    QTest::keyClick(&scene.window, Qt::Key_Up, Qt::ShiftModifier);
    QCOMPARE(layout.selectedIndexes(), (QList<int>{2}));
    QVERIFY(!layout.multiSelection());
}

void TestViewportLayout::selectionStaysWhenFocusGoesToSidebar()
{
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    auto &model = *layout.model();
    const QRect mergedCells(1, 1, 2, 2);
    QVERIFY(model.resize({4, 4}));
    QVERIFY(model.merge(mergedCells));
    scene.polish();

    auto *merged = layout.itemAt(5);
    auto *other = layout.itemAt(0);
    QVERIFY(merged && other);
    scene.focusWindow();
    merged->forceActiveFocus();
    QCOMPARE(layout.selectedIndexes(), (QList<int>{5}));
    QVERIFY(!layout.multiSelection());
    QTest::keyClick(&scene.window, Qt::Key_Right, Qt::ShiftModifier);
    const QList<int> selection{5, 7, 11};
    QCOMPARE(layout.selectedIndexes(), selection);
    QVERIFY(layout.multiSelection());

    QQuickItem sidebar(scene.container);
    sidebar.forceActiveFocus();
    QCOMPARE(scene.window.activeFocusItem(), &sidebar);
    QCOMPARE(layout.selectedIndexes(), selection);
    QVERIFY(layout.multiSelection());
    other->forceActiveFocus();
    QCOMPARE(layout.selectedIndexes(), (QList<int>{0}));
    QVERIFY(!layout.multiSelection());
}

void TestViewportLayout::mouseSelectsWholeBlocksAndTogglesFullScreen()
{
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    auto &model = *layout.model();
    scene.window.resize(601, 321);
    QVERIFY(model.resize({4, 4}));
    QVERIFY(model.merge({1, 1, 2, 2}));
    scene.polish();
    scene.focusWindow();

    const int start = 2;
    const int anchor = 5;
    auto *first = layout.itemAt(start);
    auto *merged = layout.itemAt(anchor);
    QVERIFY(first && merged);
    const auto from = layout.mapToScene(center(first)).toPoint();
    const auto to = merged->mapToScene(QPointF(merged->width() * 0.75, merged->height() * 0.75)).toPoint();
    const QList<int> expected{1, 2, 5};

    QTest::mouseClick(&scene.window, Qt::LeftButton, Qt::NoModifier, from);
    QCOMPARE(layout.currentIndex(), start);
    QCOMPARE(layout.currentItem(), first);
    QTest::mouseClick(&scene.window, Qt::LeftButton, Qt::ShiftModifier, to);
    QCOMPARE(layout.currentIndex(), start);
    QCOMPARE(layout.selectedIndexes(), expected);

    QTest::mousePress(&scene.window, Qt::LeftButton, Qt::NoModifier, from);
    QCOMPARE(layout.selectedIndexes(), (QList<int>{2}));
    QTest::mouseMove(&scene.window, to);
    QTest::mouseRelease(&scene.window, Qt::LeftButton, Qt::NoModifier, to);
    QCOMPARE(layout.selectedIndexes(), expected);

    QTest::mouseDClick(&scene.window, Qt::LeftButton, Qt::NoModifier, to);
    scene.polish();
    QCOMPARE(layout.fullScreenIndex(), anchor);
    QCOMPARE(layout.fullScreenItem(), merged);
    QCOMPARE(layout.itemAt(anchor), merged);
    layout.setCurrentIndex(-1);
    QCOMPARE(layout.fullScreenIndex(), -1);
    QCOMPARE(layout.currentIndex(), -1);
    QCOMPARE(layout.currentItem(), nullptr);
}

void TestViewportLayout::wheelZoomKeepsUnitScaleStep_data()
{
    QTest::addColumn<QSize>("size");
    QTest::newRow("multiple-viewports") << QSize(2, 2);
    QTest::newRow("single-viewport") << QSize(1, 1);
}

void TestViewportLayout::wheelZoomKeepsUnitScaleStep()
{
    QFETCH(QSize, size);
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    QVERIFY2(scene.useZoomDelegate(), qPrintable(scene.zoomDelegate.errorString()));
    auto &layout = *scene.layout;
    scene.window.resize(601, 321);
    QVERIFY(layout.model()->resize(size));
    scene.polish();
    scene.focusWindow();

    const bool expands = size != QSize(1, 1);
    const int index = size.width() * size.height() - 1;
    auto *tile = qobject_cast<Viewport *>(layout.itemAt(index));
    QVERIFY(tile);
    const auto *picture = tile->contentItem();
    const QRectF original(tile->position(), tile->size());
    const QPoint point = layout.mapToScene(original.center()).toPoint();
    scene.wheel(point, {0, -120});
    scene.wheel(point, {120, 0});
    scene.wheel(point, {0, 120}, Qt::NoModifier);
    QCOMPARE(layout.fullScreenIndex(), -1);
    QCOMPARE(picture->scale(), 1.0);

    if (expands) {
        QTest::mouseClick(&scene.window, Qt::LeftButton, Qt::NoModifier, point);
        QCOMPARE(layout.currentIndex(), index);
        QTest::mouseDClick(&scene.window, Qt::LeftButton, Qt::NoModifier, point);
        QCOMPARE(layout.fullScreenIndex(), index);
        scene.polish();
        scene.wheel(point, {0, -120});
        QCOMPARE(layout.fullScreenIndex(), -1);
        scene.polish();

        scene.wheel(point, {0, 240});
        QCOMPARE(layout.fullScreenIndex(), index);
        scene.polish();
        QTRY_COMPARE(tile->size(), layout.size());
        QCOMPARE(picture->scale(), 1.0);
        QCOMPARE(picture->position(), QPointF());
    }

    const QPoint zoomedCenter = tile->mapToScene(tile->boundingRect().center()).toPoint();
    const int expandedIndex = expands ? index : -1;
    scene.wheel(zoomedCenter, {0, 240});
    QCOMPARE(layout.fullScreenIndex(), expandedIndex);
    QTRY_COMPARE(picture->scale(), 1.2);

    scene.wheel(zoomedCenter, {0, -120});
    QCOMPARE(layout.fullScreenIndex(), expandedIndex);
    QTRY_COMPARE(picture->scale(), 1.08);
    scene.wheel(zoomedCenter, {0, -1200});
    QCOMPARE(layout.fullScreenIndex(), expandedIndex);
    QTRY_COMPARE(picture->scale(), 1.0);
    QCOMPARE(picture->position(), QPointF());

    scene.wheel(zoomedCenter, {0, -120});
    QCOMPARE(layout.fullScreenIndex(), -1);
    QCOMPARE(layout.currentIndex(), expands ? -1 : index);
    scene.polish();
    QTRY_COMPARE(QRectF(tile->position(), tile->size()), original);
}

void TestViewportLayout::dragPansZoomedPictureWithControl()
{
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    QVERIFY2(scene.useZoomDelegate(), qPrintable(scene.zoomDelegate.errorString()));
    auto &layout = *scene.layout;
    scene.window.resize(601, 321);
    QVERIFY(layout.model()->resize({2, 2}));
    scene.polish();
    scene.focusWindow();
    auto *tile = qobject_cast<Viewport *>(layout.itemAt(0));
    QVERIFY(tile);
    const auto *picture = tile->contentItem();
    scene.wheel(layout.mapToScene(center(tile)).toPoint(), {0, 120});
    QCOMPARE(layout.fullScreenIndex(), 0);
    scene.polish();
    QTRY_COMPARE(tile->size(), layout.size());

    const QPoint from = layout.mapToScene(center(tile)).toPoint();
    scene.wheel(from, {0, 1200});
    QTRY_COMPARE(picture->scale(), 2.0);
    const QPoint delta(30, -20);
    const auto initial = picture->position();
    QTest::mousePress(&scene.window, Qt::LeftButton, Qt::NoModifier, from);
    scene.dragTo(from + delta, Qt::NoModifier);
    QCOMPARE(picture->position(), initial);
    QTest::mouseRelease(&scene.window, Qt::LeftButton, Qt::NoModifier, from + delta);

    QTest::mousePress(&scene.window, Qt::LeftButton, Qt::ControlModifier, from);
    scene.dragTo(from + delta, Qt::ControlModifier);
    QCOMPARE(picture->position(), initial + delta);
    scene.dragTo(from + 2 * delta, Qt::NoModifier);
    QCOMPARE(picture->position(), initial + delta);
    QTest::mouseRelease(&scene.window, Qt::LeftButton, Qt::NoModifier, from + 2 * delta);

    QTest::mousePress(&scene.window, Qt::LeftButton, Qt::ControlModifier, from);
    scene.dragTo(from + QPoint(1000, 1000), Qt::ControlModifier);
    QCOMPARE(picture->position(), QPointF());
    scene.dragTo(from - QPoint(1000, 1000), Qt::ControlModifier);
    QCOMPARE(picture->position(), QPointF(-tile->width(), -tile->height()));
    QTest::mouseRelease(&scene.window, Qt::LeftButton, Qt::ControlModifier, from);

    layout.setSize({601, 300});
    scene.polish();
    QCOMPARE(picture->position(), QPointF(-tile->width(), -tile->height()));

    layout.setVisible(false);
    QCOMPARE(picture->scale(), 1.0);
    QCOMPARE(picture->position(), QPointF());
}

void TestViewportLayout::mergeAndDeleteActOnSelectedViewports()
{
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    auto &model = *layout.model();
    QVERIFY(model.resize({3, 3}));
    const int anchor = 0;
    const int covered = 4;
    model.get(anchor)->setUrl(QStringLiteral("anchor"));
    model.get(covered)->setUrl(QStringLiteral("covered"));
    model.get(anchor)->setVolume(0.5);
    scene.polish();
    scene.focusWindow();
    auto *tile = layout.itemAt(anchor);
    QVERIFY(tile);
    tile->forceActiveFocus();

    QTest::keyClick(&scene.window, Qt::Key_Right, Qt::ShiftModifier);
    QTest::keyClick(&scene.window, Qt::Key_Down, Qt::ShiftModifier);
    QCOMPARE(layout.selectedIndexes(), (QList<int>{0, 1, 3, 4}));
    QVERIFY(layout.mergeAvailable());
    QVERIFY(layout.toggleMerge());
    scene.polish();
    QCOMPARE(layout.itemAt(covered), tile);
    QCOMPARE(layout.selectedIndexes(), (QList<int>{0}));
    QVERIFY(!layout.multiSelection());

    model.get(anchor)->setAVFormatOptions({{QStringLiteral("probesize"), 1024}});
    for (int idx : layout.selectedIndexes()) {
        QVERIFY(QMetaObject::invokeMethod(model.get(idx), "clear"));
    }
    QVERIFY(model.get(anchor)->url().isEmpty());
    QCOMPARE(model.get(anchor)->volume(), 0.0);
    QVERIFY(model.get(anchor)->avFormatOptions().isEmpty());
    QCOMPARE(model.get(anchor)->columnSpan(), 2);
    QCOMPARE(model.get(anchor)->rowSpan(), 2);
    QCOMPARE(model.get(covered)->url(), QStringLiteral("covered"));
    QVERIFY(layout.toggleMerge());
    scene.polish();
    QVERIFY(layout.itemAt(covered) != tile);
    QCOMPARE(layout.itemAt(covered)->property("cellUrl").toString(), QStringLiteral("covered"));
}

void TestViewportLayout::mergesRectangularSelection_data()
{
    QTest::addColumn<bool>("vertical");
    QTest::newRow("row") << false;
    QTest::newRow("column") << true;
}

void TestViewportLayout::mergesRectangularSelection()
{
    QFETCH(bool, vertical);
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    auto &model = *layout.model();
    QVERIFY(model.resize({3, 3}));
    const int anchor = 0;
    const QModelIndex lastModelIdx = vertical ? model.index(2, 0) : model.index(0, 2);
    const int last = model.flatIndex(lastModelIdx);
    model.get(last)->setUrl(QStringLiteral("covered"));
    scene.polish();
    scene.focusWindow();
    auto *tile = layout.itemAt(anchor);
    const auto *end = layout.itemAt(last);
    QVERIFY(tile && end);
    const QSizeF single = tile->size();
    const QPointF corner = end->position() + QPointF(end->width(), end->height());
    tile->forceActiveFocus();

    const auto key = vertical ? Qt::Key_Down : Qt::Key_Right;
    QTest::keyClick(&scene.window, key, Qt::ShiftModifier);
    QTest::keyClick(&scene.window, key, Qt::ShiftModifier);
    const QRect cells = vertical ? QRect(0, 0, 1, 3) : QRect(0, 0, 3, 1);
    QCOMPARE(layout.selectedIndexes(), vertical ? (QList<int>{0, 3, 6}) : (QList<int>{0, 1, 2}));
    QVERIFY(layout.mergeAvailable());
    QVERIFY(layout.toggleMerge());
    scene.polish();
    QCOMPARE(model.span(model.index(0, 0)), cells.size());
    QCOMPARE(layout.itemAt(last), tile);
    QCOMPARE(layout.selectedIndexes(), (QList<int>{0}));
    QVERIFY(!layout.multiSelection());
    QVERIFY(near(tile->x() + tile->width(), corner.x()));
    QVERIFY(near(tile->y() + tile->height(), corner.y()));
    QVERIFY(near(vertical ? tile->width() : tile->height(), vertical ? single.width() : single.height()));

    QVERIFY(layout.mergeAvailable());
    QVERIFY(layout.toggleMerge());
    scene.polish();
    QCOMPARE(model.span(model.index(0, 0)), QSize(1, 1));
    QVERIFY(layout.itemAt(last) != tile);
    QCOMPARE(layout.itemAt(last)->property("cellUrl").toString(), QStringLiteral("covered"));
    QCOMPARE(tile->size(), single);
}

void TestViewportLayout::wholeLayoutMergeIsUnavailable()
{
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    auto &model = *layout.model();
    QVERIFY(model.resize({3, 2}));
    scene.polish();
    scene.focusWindow();
    auto *tile = layout.itemAt(0);
    QVERIFY(tile);
    tile->forceActiveFocus();

    QTest::keyClick(&scene.window, Qt::Key_Right, Qt::ShiftModifier);
    QTest::keyClick(&scene.window, Qt::Key_Down, Qt::ShiftModifier);
    QCOMPARE(layout.selectedIndexes(), (QList<int>{0, 1, 3, 4}));
    QVERIFY(layout.mergeAvailable());
    QTest::keyClick(&scene.window, Qt::Key_Right, Qt::ShiftModifier);
    QCOMPARE(layout.selectedIndexes(), (QList<int>{0, 1, 2, 3, 4, 5}));
    QVERIFY(!layout.mergeAvailable());
    QVERIFY(!layout.toggleMerge());
    QCOMPARE(model.span(model.index(0, 0)), QSize(1, 1));

    QVERIFY(model.merge({0, 0, 3, 2}));
    QCOMPARE(layout.selectedIndexes(), (QList<int>{0}));
    QVERIFY(layout.mergeAvailable());
    QVERIFY(layout.toggleMerge());
    QCOMPARE(model.span(model.index(0, 0)), QSize(1, 1));
}

void TestViewportLayout::mergeGrowsSelectedBlock_data()
{
    QTest::addColumn<bool>("fromBlock");
    QTest::addColumn<bool>("fromSidebar");
    QTest::newRow("block-to-cell") << true << false;
    QTest::newRow("cell-to-block") << false << false;
    QTest::newRow("cell-to-block-from-sidebar") << false << true;
}

void TestViewportLayout::mergeGrowsSelectedBlock()
{
    QFETCH(bool, fromBlock);
    QFETCH(bool, fromSidebar);
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    auto &model = *layout.model();
    QVERIFY(model.resize({3, 3}));
    const int anchor = 0;
    const int cell = 2;
    model.get(cell)->setUrl(QStringLiteral("cell"));
    QVERIFY(model.merge({0, 0, 2, 1}));
    scene.polish();
    scene.focusWindow();
    auto *block = layout.itemAt(anchor);
    auto *single = layout.itemAt(cell);
    QVERIFY(block && single && block != single);

    (fromBlock ? block : single)->forceActiveFocus();
    QTest::keyClick(&scene.window, fromBlock ? Qt::Key_Right : Qt::Key_Left, Qt::ShiftModifier);
    const QRect cells(0, 0, 3, 1);
    QCOMPARE(layout.selectedIndexes(), (QList<int>{0, 2}));
    QVERIFY(layout.multiSelection());
    QVERIFY(layout.mergeAvailable());
    QQuickItem sidebar(scene.container);
    if (fromSidebar) {
        sidebar.forceActiveFocus();
    }
    QVERIFY(layout.toggleMerge());
    scene.polish();

    QCOMPARE(model.span(model.index(0, 0)), cells.size());
    QCOMPARE(layout.itemAt(cell), block);
    QCOMPARE(layout.scopedFocusItem(), block);
    QCOMPARE(scene.window.activeFocusItem(), fromSidebar ? &sidebar : block);
    QCOMPARE(layout.currentIndex(), anchor);
    QCOMPARE(layout.selectedIndexes(), (QList<int>{0}));
    QVERIFY(!layout.multiSelection());

    if (fromSidebar) {
        layout.forceActiveFocus();
        QCOMPARE(scene.window.activeFocusItem(), block);
        QCOMPARE(layout.currentIndex(), anchor);
    }

    QVERIFY(layout.mergeAvailable());
    QVERIFY(layout.toggleMerge());
    QCOMPARE(layout.currentIndex(), anchor);
    scene.polish();
    QCOMPARE(model.span(model.index(0, 0)), QSize(1, 1));
    QCOMPARE(layout.itemAt(cell)->property("cellUrl").toString(), QStringLiteral("cell"));
    QCOMPARE(layout.itemAt(anchor), block);
    QCOMPARE(layout.scopedFocusItem(), block);
    QCOMPARE(layout.currentIndex(), anchor);
    QCOMPARE(layout.selectedIndexes(), (QList<int>{0}));
    QVERIFY(!layout.mergeAvailable());
}

void TestViewportLayout::followsSpansChangedInTheModel()
{
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    auto &model = *layout.model();
    QVERIFY(model.resize({3, 3}));
    scene.polish();
    scene.focusWindow();
    auto *anchor = layout.itemAt(0);
    const QPointer<QQuickItem> covered = layout.itemAt(4);
    QVERIFY(anchor && covered);
    covered->forceActiveFocus();
    QCOMPARE(layout.currentIndex(), 4);

    QVERIFY(model.merge({0, 0, 2, 2}));
    QCOMPARE(layout.currentIndex(), 0);
    QCOMPARE(layout.selectedIndexes(), (QList<int>{0}));
    QCOMPARE(scene.window.activeFocusItem(), anchor);
    scene.polish();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    QVERIFY(!covered);
    QCOMPARE(layout.itemAt(4), anchor);
    QCOMPARE(layout.indexAt(anchor->x() + anchor->width() - 1, anchor->y() + anchor->height() - 1), 0);

    model.get(0)->setColumnSpan(1);
    scene.polish();
    QCOMPARE(layout.itemAt(3), anchor);
    QVERIFY(layout.itemAt(1) && layout.itemAt(1) != anchor);
    QVERIFY(layout.itemAt(4) && layout.itemAt(4) != anchor);
    QCOMPARE(layout.currentIndex(), 0);

    QTest::keyClick(&scene.window, Qt::Key_Down);
    QCOMPARE(layout.currentIndex(), 6);
}

void TestViewportLayout::singleViewportIsCurrentWithoutClick()
{
    Scene scene;
    QVERIFY2(scene.layout, qPrintable(scene.error));
    auto &layout = *scene.layout;
    QVERIFY(layout.model()->resize({1, 1}));
    scene.polish();
    QCOMPARE(layout.currentIndex(), 0);
    QCOMPARE(layout.currentItem(), layout.itemAt(0));
    layout.setCurrentIndex(-1);
    QCOMPARE(layout.currentIndex(), -1);
    QCOMPARE(layout.currentItem(), nullptr);
}

QTEST_MAIN(TestViewportLayout)
#include "tst_viewportlayout.moc"
