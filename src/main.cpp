#include <QTranslator>
#include <QGuiApplication>
#include <QPalette>
#include <QQmlApplicationEngine>
#include <QQuickWindow>

#include "qmlavplayer.h"

#include "clipboard.h"
#include "eventfilter.h"
#include "singleapplication.h"
#include "context.h"
#include "viewport.h"
#include "viewportlayoutcollectionmodel.h"
#include "viewportlayout.h"

void applyDarkPalette()
{
    QPalette palette;
    palette.setColor(QPalette::Window, QColor(QStringLiteral("#2b2e32")));
    palette.setColor(QPalette::WindowText, QColor(QStringLiteral("#f2f2f2")));
    palette.setColor(QPalette::Base, QColor(QStringLiteral("#202225")));
    palette.setColor(QPalette::AlternateBase, QColor(QStringLiteral("#2b2e32")));
    palette.setColor(QPalette::Text, QColor(QStringLiteral("#f2f2f2")));
    palette.setColor(QPalette::Button, QColor(QStringLiteral("#45484b")));
    palette.setColor(QPalette::ButtonText, QColor(QStringLiteral("#f5f5f5")));
    palette.setColor(QPalette::BrightText, QColor(QStringLiteral("#ff6b6b")));
    palette.setColor(QPalette::Highlight, QColor(QStringLiteral("#2d7ff9")));
    palette.setColor(QPalette::HighlightedText, QColor(QStringLiteral("#ffffff")));
    palette.setColor(QPalette::Light, QColor(QStringLiteral("#4a4d51")));
    palette.setColor(QPalette::Midlight, QColor(QStringLiteral("#5a5d61")));
    palette.setColor(QPalette::Mid, QColor(QStringLiteral("#666a6f")));
    palette.setColor(QPalette::Dark, QColor(QStringLiteral("#1e1f22")));
    palette.setColor(QPalette::Shadow, QColor(QStringLiteral("#151618")));
    palette.setColor(QPalette::ToolTipBase, QColor(QStringLiteral("#ffffff")));
    palette.setColor(QPalette::ToolTipText, QColor(QStringLiteral("#000000")));
    palette.setColor(QPalette::Disabled, QPalette::WindowText, QColor(QStringLiteral("#8a8f94")));
    palette.setColor(QPalette::Disabled, QPalette::Text, QColor(QStringLiteral("#8a8f94")));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(QStringLiteral("#8a8f94")));
    QGuiApplication::setPalette(palette);
}

void registerQmlTypes()
{
    qmlRegisterSingletonType<Context>("CCTV_Viewer.Core", 1, 0, "Context",
                                      []([[maybe_unused]] QQmlEngine *engine,
                                         [[maybe_unused]] QJSEngine *scriptEngine) -> QObject * {
        return new Context();
    });
    qmlRegisterSingletonType<Clipboard>("CCTV_Viewer.Utils", 1, 0, "Clipboard",
                                                []([[maybe_unused]] QQmlEngine *engine,
                                                   [[maybe_unused]] QJSEngine *scriptEngine) -> QObject * {
                                                    return new Clipboard();
                                                });
    qmlRegisterSingletonType<SingleApplication>("CCTV_Viewer.Utils", 1, 0, "SingleApplication",
                                                []([[maybe_unused]] QQmlEngine *engine,
                                                   [[maybe_unused]] QJSEngine *scriptEngine) -> QObject * {
        return new SingleApplication();
    });

    qmlRegisterType<QmlAVPlayer>("CCTV_Viewer.Multimedia", 1, 0, "QmlAVPlayer");
    // activeFocusOnTab comes from revision 1 of QQuickItem
    qmlRegisterRevision<QQuickItem, 1>("CCTV_Viewer.Templates", 1, 0);
    qmlRegisterType<Viewport>("CCTV_Viewer.Templates", 1, 0, "Viewport");
    qmlRegisterType<ViewportLayout>("CCTV_Viewer.Templates", 1, 0, "ViewportLayout");
    qmlRegisterType<ViewportLayoutItem>("CCTV_Viewer.Models", 1, 0, "ViewportLayoutItem");
    qmlRegisterType<ViewportLayoutModel>("CCTV_Viewer.Models", 1, 0, "ViewportLayoutModel");
    qmlRegisterType<ViewportLayoutCollectionModel>("CCTV_Viewer.Models", 1, 0, "ViewportLayoutCollectionModel");

    qmlRegisterType<EventFilter>("CCTV_Viewer.Utils", 1, 0, "EventFilter");
}

int main(int argc, char *argv[])
{
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);

#if defined(APP_NAME)
    QCoreApplication::setApplicationName(QLatin1String(APP_NAME));
#endif
#if defined(APP_VERSION)
    QCoreApplication::setApplicationVersion(QLatin1String(APP_VERSION));
#endif
#if defined(ORG_NAME)
    QCoreApplication::setOrganizationName(QLatin1String(ORG_NAME));
#endif
#if defined(ORG_DOMAIN)
    QCoreApplication::setOrganizationDomain(QLatin1String(ORG_DOMAIN));
#endif

    qInfo() << "CCTV Viewer version:" << APP_VERSION;

    registerQmlTypes();

    QGuiApplication app(argc, argv);
    applyDarkPalette();
    QQmlApplicationEngine engine;
    QTranslator translator;
    const QString locale = QLocale::system().name();
    translator.load(QLatin1String("cctv-viewer_") + locale, QLatin1String(":/translations/"));
    app.installTranslator(&translator);
    app.setWindowIcon(QIcon(QLatin1String(":/images/cctv-viewer.svg")));

    Context::init();

    engine.addImportPath(":/src/imports");
    const QUrl url(QStringLiteral("qrc:/src/RootWindow.qml"));
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreated, &app, [url](QObject *obj, const QUrl &objUrl) {
        if (!obj && url == objUrl)
            QCoreApplication::exit(-1);
    }, Qt::QueuedConnection);
    engine.load(url);

    // NOTE: Debug
    // Testing Right-to-left User Interfaces...
    // (This code must be removed!!!)
//    QGuiApplication::setLayoutDirection(Qt::RightToLeft);

    return app.exec();
}
