#define WHAT_DESKTOP_QML_URL "qrc:/qt/qml/WHAT/Desktop/"
#include <QApplication>
#include <QFontDatabase>
#include <QIcon>
#include <QJSValue>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlContext>
#include <QQmlPropertyMap>
#include "modules/desktop/DesktopIconLibrary.h"
#include <QQuickItem>
#include <QQuickRenderControl>
#include <QQuickRenderTarget>
#include <QQuickWindow>
#include <QSettings>
#include <QSemaphore>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QThreadPool>
#include <QtTest>

class BorderRenderTests : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase()
    {
        // Select the renderer once, before any of the test windows exist.
        QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
    }

    void mdiLookupLeavesTheGuiResponsiveUntilIconsAreReady()
    {
        // Run first in a fresh process. Hold the worker so readiness does not depend on machine speed.
        auto *pool = QThreadPool::globalInstance();
        const int previousMax = pool->maxThreadCount();
        pool->setMaxThreadCount(1);
        QSemaphore entered, release;
        pool->start([&] { entered.release(); release.tryAcquire(1, 10000); });
        auto restore = qScopeGuard([&] {
            release.release();
            pool->waitForDone();
            pool->setMaxThreadCount(previousMax);
        });
        QVERIFY(entered.tryAcquire(1, 5000));
        DesktopIconLibrary library;
        QVERIFY(!library.ready());
        QCOMPARE(library.count(), 0);
        QVERIFY(library.pathFor("mdi:view-grid").isEmpty());
        QVERIFY(library.search("grid").isEmpty());
        QSignalSpy loaded(&library, &DesktopIconLibrary::readyChanged);
        release.release();
        QTRY_COMPARE(loaded.size(), 1);
        QVERIFY(library.ready());
        QVERIFY(!library.pathFor("mdi:view-grid").isEmpty());
    }

    void svgGlyphsRenderAtMultipleSizes()
    {
        QQuickRenderControl renderer;
        QQuickWindow window(&renderer);
        window.setColor(Qt::transparent);
        QQmlEngine engine;
        DesktopIconLibrary library;
        QTRY_VERIFY(library.ready());
        QQmlPropertyMap backend;
        backend.insert("iconLibrary", QVariant::fromValue(&library));
        backend.insert("accentColor", QColor("#1eb9e8"));
        engine.rootContext()->setContextProperty("backendManager", &backend);
        QQmlComponent component(&engine, QUrl(WHAT_DESKTOP_QML_URL "controls/Glyph.qml"));
        std::unique_ptr<QObject> object(component.createWithInitialProperties({{"ink", QColor(Qt::green)}}));
        QVERIFY2(object, qPrintable(component.errorString()));
        auto *glyph = qobject_cast<QQuickItem *>(object.get());
        QVERIFY(glyph);
        glyph->setParentItem(window.contentItem());
        glyph->setPosition(QPointF(8, 8));
        const auto paths = object->property("paths").value<QJSValue>().toVariant().toMap();
        QVERIFY(paths.size() >= 20);
        auto names = paths.keys();
        names.append({"mdi:account", "mdi:home-outline", "mdi:fan", "mdi:lightbulb-outline"});
        for (const int size : {16, 80}) {
            const auto dpr = window.devicePixelRatio();
            window.resize(size + 16, size + 16);
            window.contentItem()->setSize(QSizeF(size + 16, size + 16));
            glyph->setSize(QSizeF(size, size));
            QImage pixels(QSize(qCeil((size+16)*dpr), qCeil((size+16)*dpr)), QImage::Format_ARGB32_Premultiplied);
            pixels.setDevicePixelRatio(dpr);
            window.setRenderTarget(QQuickRenderTarget::fromPaintDevice(&pixels));
            for (const auto &name : names) {
                glyph->setProperty("name", name);
                pixels.fill(Qt::transparent);
                renderer.polishItems();
                renderer.sync();
                renderer.render();
                int painted = 0;
                for (int y = 0; y < pixels.height(); ++y)
                    for (int x = 0; x < pixels.width(); ++x)
                        painted += pixels.pixelColor(x, y).alpha() > 50;
                QVERIFY2(painted > 5, qPrintable(name + " at " + QString::number(size)));
            }
            window.setRenderTarget({});
        }
        renderer.invalidate();

    }

    void borderCoverageAcrossZoomAndSubpixelPositions()
    {
        // Render only a synthetic card into memory: no native window or screen capture.
        QTemporaryDir directory;
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, directory.path());
        QCoreApplication::setOrganizationName("WhatDesktopBorderTests");
        QCoreApplication::setApplicationName("WhatDesktopBorderTests");
#ifdef Q_OS_WIN
        QFontDatabase::addApplicationFont("C:/Windows/Fonts/segoeui.ttf");
#endif
        for (bool compact : {false, true}) {
            QQuickRenderControl renderer;
            QQuickWindow window(&renderer);
            window.setColor(Qt::black);
            QQmlEngine engine;
            QQmlComponent component(&engine, QUrl(WHAT_DESKTOP_QML_URL "WidgetCard.qml"));
            std::unique_ptr<QObject> object(component.createWithInitialProperties({
                {"width", 240}, {"height", compact ? 44 : 180}, {"selected", true},
                {"compactNavigation", compact}, {"accent", QColor(Qt::green)},
                {"bodyColor", QColor(Qt::black)}, {"modelId", compact ? "chip" : "card"}
            }));
            QVERIFY2(object, qPrintable(component.errorString()));
            QQuickItem world(window.contentItem());
            world.setTransformOrigin(QQuickItem::TopLeft);
            auto *card = qobject_cast<QQuickItem *>(object.get());
            QVERIFY(card);
            card->setParentItem(&world);
            QTest::qWait(180);
            const auto dpr = window.devicePixelRatio();
            for (double zoom : {0.3, 0.5, 0.67, 0.8, 1.0, 1.25, 1.5, 2.0, 3.0, 4.0}) {
                world.setScale(zoom);
                card->setProperty("viewZoom", zoom);
                const QSize size(qCeil(240 * zoom + 80), qCeil(card->height() * zoom + 80));
                window.resize(size);
                window.contentItem()->setSize(size);
                QImage pixels(QSize(qCeil(size.width()*dpr), qCeil(size.height()*dpr)), QImage::Format_ARGB32_Premultiplied);
                pixels.setDevicePixelRatio(dpr);
                window.setRenderTarget(QQuickRenderTarget::fromPaintDevice(&pixels));
                for (double phase : {0.0, 0.25, 0.5, 0.75}) {
                    world.setPosition(QPointF(32 + phase/dpr, 32 + phase/dpr));
                    renderer.polishItems();
                    renderer.sync();
                    renderer.render();
                    const auto bounds = card->mapRectToScene(QRectF(0, 0, card->width(), card->height()));
                    const QRectF physical(bounds.topLeft()*dpr, bounds.size()*dpr);
                    for (int edge = 0; edge < 4; ++edge) {
                        const bool vertical = edge < 2;
                        const auto position = vertical ? QPointF(edge == 0 ? physical.left() : physical.right(), physical.center().y())
                                                       : QPointF(physical.center().x(), edge == 2 ? physical.top() : physical.bottom());
                        double coverage = 0;
                        for (int offset = -4; offset <= 4; ++offset) {
                            const auto color = pixels.pixelColor(qFloor(position.x()) + (vertical ? offset : 0),
                                                                 qFloor(position.y()) + (vertical ? 0 : offset));
                            coverage += qMax(0, color.green() - qMax(color.red(), color.blue())) / 255.0;
                        }
                        const auto detail = QString("kind=%1 zoom=%2 dpr=%3 phase=%4 edge=%5 green coverage=%6")
                            .arg(compact ? "chip" : "card").arg(zoom).arg(dpr).arg(phase).arg(edge).arg(coverage);
                        QVERIFY2(coverage >= 0.60 && coverage <= 1.60, qPrintable(detail));
                    }
                }
                window.setRenderTarget({});
            }
            renderer.invalidate();
        }
    }
};

QTEST_MAIN(BorderRenderTests)
#include "desktop_border_tests.moc"
